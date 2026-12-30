#include "hlsfetch.h"

#include <QDir>
#include <QFile>
#include <QNetworkReply>
#include <QSaveFile>
#include <QTimer>
#include <QtMath>
#include <algorithm>

using namespace Qt::StringLiterals;

// The same limits the desktop gives yt-dlp: 4 at a time, 10 retries with growing pauses, 20 s timeout.
static constexpr int Parallel = 4, Retries = 10, TimeoutMs = 20000;

HlsFetch::Playlist HlsFetch::parse(const QByteArray &text, const QUrl &url)
{
    if (!text.contains("#EXTM3U"))
        return {{}, {}, u"The server sent no playlist"_s};
    Playlist out;
    double seconds = 0;
    for (const QString &raw : QString::fromUtf8(text).split(u'\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith("#EXT-X-STREAM-INF"_L1))
            return {{}, {}, u"The server sent a list of streams instead of one"_s};
        if (line.startsWith("#EXT-X-KEY"_L1) && !line.contains("METHOD=NONE"_L1))
            return {{}, {}, u"This server's video is encrypted and can't be saved on Android"_s};
        if (line.startsWith("#EXT-X-MAP"_L1) || line.startsWith("#EXT-X-BYTERANGE"_L1))
            return {{}, {}, u"This server's video format can't be saved on Android"_s};
        if (line.startsWith("#EXTINF:"_L1))
            seconds = line.mid(8).section(u',', 0, 0).toDouble();
        if (!line.isEmpty() && !line.startsWith(u'#')) {
            out.pieces.append(url.resolved(QUrl(line)));
            out.seconds.append(std::exchange(seconds, 0));
        }
    }
    if (out.pieces.isEmpty())
        out.error = u"The playlist is empty"_s;
    return out;
}

QByteArray HlsFetch::cleanTs(const QByteArray &piece)
{
    constexpr int Packet = 188;
    for (qsizetype at = 0; at < qMin<qsizetype>(piece.size(), 64 * 1024); ++at)
        if (piece.size() - at >= 3 * Packet && piece[at] == 0x47 && piece[at + Packet] == 0x47 && piece[at + 2 * Packet] == 0x47)
            return piece.mid(at);
    return {};
}

QNetworkReply *HlsFetch::get(const QUrl &url, qint64 from)
{
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, Net::UserAgent);
    if (!m_from.referer.isEmpty())
        req.setRawHeader("Referer", m_from.referer.toUtf8());
    if (!m_from.origin.isEmpty())
        req.setRawHeader("Origin", m_from.origin.toUtf8());
    if (from > 0)
        req.setRawHeader("Range", "bytes=" + QByteArray::number(from) + '-');
    req.setTransferTimeout(TimeoutMs);
    QNetworkReply *reply = m_nam.get(req);
    m_replies.append(reply);
    connect(reply, &QObject::destroyed, this, [this, reply] { m_replies.removeOne(reply); });
    return reply;
}

void HlsFetch::start(const QUrl &url, bool hls, const Net::Origin &from, const QString &file)
{
    stop();
    m_url = url;
    m_from = from;
    m_file = file;
    m_bytes = 0;
    m_done = m_busy = 0;
    m_clock.start();
    if (hls)
        loadPlaylist(0);
    else
        fetchWhole(0);
}

void HlsFetch::stop()
{
    ++m_run;
    for (QNetworkReply *reply : std::exchange(m_replies, {})) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void HlsFetch::end(const QString &error)
{
    stop();
    emit finished(error);
}

// Pauses of 1, 2, 4, 8, then 10 seconds, like yt-dlp's exp=1:10.
void HlsFetch::retry(int tries, std::function<void()> again, const QString &why)
{
    if (tries >= Retries) {
        end(why);
        return;
    }
    QTimer::singleShot(qMin(10, 1 << tries) * 1000, this, [this, run = m_run, again] {
        if (run == m_run)
            again();
    });
}

void HlsFetch::loadPlaylist(int tries)
{
    QNetworkReply *reply = get(m_url);
    connect(reply, &QNetworkReply::finished, this, [=, this, run = m_run] {
        reply->deleteLater();
        if (run != m_run)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            retry(tries + 1, [=, this] { loadPlaylist(tries + 1); }, u"The download was interrupted"_s);
            return;
        }
        const Playlist list = parse(reply->readAll(), reply->url());
        if (!list.error.isEmpty()) {
            end(list.error);
            return;
        }
        m_pieces = list.pieces;
        m_seconds = list.seconds;
        if (!QDir().mkpath(m_file + u".parts"_s)) {
            end(u"Can't write to "_s + QFileInfo(m_file).path());
            return;
        }
        m_missing.clear();
        for (int i = 0; i < m_pieces.size(); ++i)
            if (QFile::exists(piecePath(i)))
                ++m_done;
            else
                m_missing.append(i);
        report(100.0 * m_done / m_pieces.size());
        startPieces();
    });
}

QString HlsFetch::piecePath(int index) const
{
    return m_file + u".parts/"_s + QString::number(index).rightJustified(5, u'0');
}

void HlsFetch::startPieces()
{
    if (m_missing.isEmpty() && m_busy == 0) {
        join();
        return;
    }
    while (m_busy < Parallel && !m_missing.isEmpty()) {
        ++m_busy;
        fetchPiece(m_missing.takeFirst(), 0);
    }
}

void HlsFetch::fetchPiece(int index, int tries)
{
    QNetworkReply *reply = get(m_pieces[index]);
    connect(reply, &QNetworkReply::finished, this, [=, this, run = m_run] {
        reply->deleteLater();
        if (run != m_run)
            return;
        const QByteArray ts = reply->error() == QNetworkReply::NoError ? cleanTs(reply->readAll()) : QByteArray();
        if (ts.isEmpty()) { // a dropped connection, or an error page instead of video
            retry(tries + 1, [=, this] { fetchPiece(index, tries + 1); }, u"A piece of the video is missing on the server"_s);
            return;
        }
        QSaveFile f(piecePath(index));
        if (!f.open(QIODevice::WriteOnly) || f.write(ts) != ts.size() || !f.commit()) {
            end(u"Can't write to "_s + QFileInfo(m_file).path());
            return;
        }
        m_bytes += ts.size();
        ++m_done;
        --m_busy;
        report(100.0 * m_done / m_pieces.size());
        startPieces();
    });
}

void HlsFetch::join()
{
    const QString name = QFileInfo(m_file).fileName();
    QSaveFile out(m_file), list(m_file + u".m3u8"_s);
    if (!out.open(QIODevice::WriteOnly) || !list.open(QIODevice::WriteOnly)) {
        end(u"Can't write to "_s + QFileInfo(m_file).path());
        return;
    }
    QByteArray text;
    for (int i = 0; i < m_pieces.size(); ++i) {
        QFile piece(piecePath(i));
        const qint64 at = out.pos();
        if (!piece.open(QIODevice::ReadOnly) || out.write(piece.readAll()) != piece.size()) {
            out.cancelWriting();
            end(u"Can't write to "_s + QFileInfo(m_file).path());
            return;
        }
        text += u"#EXTINF:%1,\n#EXT-X-BYTERANGE:%2@%3\n%4\n"_s.arg(m_seconds[i], 0, 'f', 6).arg(piece.size()).arg(at).arg(name).toUtf8();
    }
    const double longest = *std::max_element(m_seconds.cbegin(), m_seconds.cend());
    list.write("#EXTM3U\n#EXT-X-VERSION:4\n#EXT-X-PLAYLIST-TYPE:VOD\n#EXT-X-MEDIA-SEQUENCE:0\n#EXT-X-TARGETDURATION:"
               + QByteArray::number(qCeil(longest)) + '\n' + text + "#EXT-X-ENDLIST\n");
    if (!out.commit() || !list.commit()) {
        end(u"Can't write to "_s + QFileInfo(m_file).path());
        return;
    }
    QDir(m_file + u".parts"_s).removeRecursively();
    end({});
}

// A single file (not HLS): continue it with a range request.
void HlsFetch::fetchWhole(int tries)
{
    auto part = std::make_shared<QFile>(m_file + u".part"_s);
    if (!part->open(QIODevice::ReadWrite)) {
        end(u"Can't write to "_s + QFileInfo(m_file).path());
        return;
    }
    const qint64 have = part->size();
    auto kept = std::make_shared<qint64>(0);
    QNetworkReply *reply = get(m_url, have);
    const auto status = [reply] { return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); };
    connect(reply, &QNetworkReply::metaDataChanged, this, [=] {
        // A server that ignores the range sends everything again; an error page leaves the part alone.
        *kept = status() == 200 ? 0 : have;
        part->resize(*kept);
        part->seek(*kept);
    });
    connect(reply, &QNetworkReply::readyRead, this, [=, this] {
        const QByteArray data = reply->readAll();
        if (status() >= 300)
            return; // the body of an error, not video
        if (part->write(data) != data.size()) {
            end(u"Can't write to "_s + QFileInfo(m_file).path());
            return;
        }
        m_bytes += data.size();
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [=, this](qint64 got, qint64 total) {
        if (total > 0)
            report(100.0 * double(*kept + got) / double(*kept + total));
    });
    connect(reply, &QNetworkReply::finished, this, [=, this, run = m_run] {
        reply->deleteLater();
        if (run != m_run)
            return;
        part->close();
        // 416: the range starts at the end, so an earlier try already got all of it.
        const bool complete = status() == 416 && have > 0;
        if (reply->error() != QNetworkReply::NoError && !complete) {
            retry(tries + 1, [=, this] { fetchWhole(tries + 1); }, u"The download was interrupted"_s);
            return;
        }
        QFile::remove(m_file);
        if (!QFile::rename(part->fileName(), m_file)) {
            end(u"Can't write to "_s + QFileInfo(m_file).path());
            return;
        }
        end({});
    });
}

void HlsFetch::report(double percent)
{
    const double seconds = m_clock.elapsed() / 1000.0;
    const QString speed = seconds > 1 && m_bytes > 0 ? u"%1MiB/s"_s.arg(m_bytes / seconds / (1024 * 1024), 0, 'f', 2) : QString();
    emit progress(percent, speed);
}
