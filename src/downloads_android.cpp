#include "downloads.h"

#include <QCoreApplication>
#include <QDir>
#include <QJniObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <algorithm>

using namespace Qt::StringLiterals;

// The app's own storage: no storage permission, and removed together with the app.
QString Downloads::folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/Anime"_s;
}

void Downloads::setUpWork()
{
    connect(&m_fetch, &HlsFetch::progress, this, [this](double percent, const QString &speed) {
        if (m_step != Video)
            return;
        m_percent = percent;
        m_speed = speed;
        emit progressed();
    });
    connect(&m_fetch, &HlsFetch::finished, this, &Downloads::fetched);
    connect(this, &Downloads::changed, this, [this] {
        keepAwake(std::any_of(m_items.cbegin(), m_items.cend(), [](const QVariant &v) {
            const QVariant state = v.toMap().value(u"state"_s);
            return state == "queued"_L1 || state == "active"_L1;
        }));
    });
    // Left running, the service would keep the ended app alive with its notification.
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { keepAwake(false); });
}

// Android freezes apps in the background; a foreground service keeps the downloads going.
void Downloads::keepAwake(bool on)
{
    QJniObject::callStaticMethod<void>("org/hayai/DownloadService", "keepAwake", "(Landroid/content/Context;Z)V",
                                       QNativeInterface::QAndroidApplication::context().object(), jboolean(on));
}

void Downloads::stopWork()
{
    m_fetch.stop();
}

void Downloads::fetch()
{
    const bool audio = m_step == Audio;
    // Finished in an earlier try (prepare() deletes it when the server changed): only the rest is fetched.
    const QString done = partial(audio ? u"audio.ts"_s : u"video.ts"_s);
    if (QFile::exists(done) && (!m_source.hls || QFile::exists(done + u".m3u8"_s))) {
        QTimer::singleShot(0, this, [this, run = m_run] {
            if (run == m_run)
                fetched({});
        });
        return;
    }
    m_fetch.start(audio ? m_source.video.audio : m_source.video.url, m_source.hls, m_source.from,
                  partial(audio ? u"audio.ts"_s : u"video.ts"_s));
}

void Downloads::fetched(const QString &error)
{
    if (m_step == Idle)
        return;
    if (!error.isEmpty()) {
        tryAgain(error);
        return;
    }
    if (m_step == Video && !m_source.video.audio.isEmpty()) {
        m_step = Audio;
        fetch();
        return;
    }
    merge();
}

// There is no ffmpeg to join them, so the episode stays a folder: picture and sound files with
// playlists of their pieces, one playlist that puts both together, and the subtitles beside them.
void Downloads::merge()
{
    m_step = Merging;
    QString file = partial(u"video.ts"_s); // a single file (not HLS) needs no playlist
    if (m_source.hls) {
        QByteArray master = "#EXTM3U\n";
        if (!m_source.video.audio.isEmpty())
            master += "#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID=\"audio\",NAME=\"Audio\",DEFAULT=YES,AUTOSELECT=YES,URI=\"audio.ts.m3u8\"\n"
                      "#EXT-X-STREAM-INF:BANDWIDTH=1000000,AUDIO=\"audio\"\n";
        else
            master += "#EXT-X-STREAM-INF:BANDWIDTH=1000000\n";
        master += "video.ts.m3u8\n";
        file = partial(u"index.m3u8"_s);
        QSaveFile f(file);
        if (!f.open(QIODevice::WriteOnly) || f.write(master) != master.size() || !f.commit()) {
            fail(u"Can't write to "_s + folder());
            return;
        }
    }
    QString subtitles;
    if (!m_source.subtitleFile.isEmpty()) {
        subtitles = partial(u"subtitles.vtt"_s);
        if (!QFile::rename(m_source.subtitleFile, subtitles)) {
            fail(u"Can't write to "_s + folder());
            return;
        }
    }
    const QString to = target();
    QDir(to).removeRecursively();
    QDir().mkpath(QFileInfo(to).path());
    if (!QDir().rename(partial(), to)) {
        fail(u"Can't write to "_s + folder());
        return;
    }
    qint64 bytes = 0;
    for (const QFileInfo &f : QDir(to).entryInfoList(QDir::Files))
        bytes += f.size();
    const auto moved = [&](const QString &path) { return path.isEmpty() ? QString() : to + u'/' + QFileInfo(path).fileName(); };
    saved({{u"file"_s, moved(file)}, {u"folder"_s, to}, {u"hls"_s, m_source.hls}, {u"subtitles"_s, moved(subtitles)},
           {u"burnedIn"_s, m_source.burnedIn},
           {u"bytes"_s, bytes}});
}
