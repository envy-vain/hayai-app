#include "downloads.h"

#include "platform.h"

#include <QDir>
#include <QRegularExpression>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

QString Downloads::folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + u"/Anime"_s;
}

void Downloads::setUpWork()
{
    Platform::setUp(m_process);
    m_process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_process, &QProcess::readyRead, this, [this] {
        static const QRegularExpression line(u"HAYAI\\s+([\\d.]+)%\\s+(\\S+)"_s);
        while (m_process.canReadLine()) {
            const auto match = line.match(QString::fromUtf8(m_process.readLine()));
            if (!match.hasMatch() || m_step != Video)
                continue;
            m_percent = match.captured(1).toDouble();
            m_speed = match.captured(2).startsWith(u'U') ? QString() : match.captured(2);
            emit progressed();
        }
    });
    connect(&m_process, &QProcess::finished, this, &Downloads::finishFetch);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            fail(m_process.program() + u" isn't installed"_s);
    });
}

void Downloads::stopWork()
{
    if (m_process.state() != QProcess::NotRunning)
        Platform::stop(m_process);
}

void Downloads::fetch()
{
    const bool audio = m_step == Audio;
    QStringList args{u"--ignore-config"_s, u"--newline"_s, u"--no-warnings"_s, u"--progress"_s,
                     u"--progress-template"_s, u"download:HAYAI %(progress._percent_str)s %(progress._speed_str)s"_s,
                     u"-N"_s, u"4"_s, u"--retries"_s, u"10"_s, u"--fragment-retries"_s, u"10"_s,
                     u"--retry-sleep"_s, u"fragment:exp=1:10"_s, u"--socket-timeout"_s, u"20"_s,
                     u"--abort-on-unavailable-fragments"_s, u"--fixup"_s, u"never"_s,
                     u"-o"_s, partial(audio ? u"audio.ts"_s : u"video.ts"_s).replace(u'%', u"%%"_s)};
    if (!m_source.from.referer.isEmpty())
        args << u"--referer"_s << m_source.from.referer;
    if (!m_source.from.origin.isEmpty())
        args << u"--add-header"_s << u"Origin:"_s + m_source.from.origin;
    args << u"--"_s << (audio ? m_source.video.audio : m_source.video.url).toString(QUrl::FullyEncoded);
    m_process.start(Platform::program(u"yt-dlp"_s), args);
}

void Downloads::finishFetch(int exitCode)
{
    if (m_step == Idle)
        return;
    const bool ok = exitCode == 0 && m_process.exitStatus() == QProcess::NormalExit;
    if (m_step == Merging) {
        const QString made = partial(u"done.mkv"_s);
        if (!ok || !QFile::exists(made)) {
            tryAgain(u"The saved video was damaged"_s);
            return;
        }
        const QString file = target() + u".mkv"_s;
        QDir().mkpath(QFileInfo(file).path());
        QFile::remove(file);
        if (!QFile::rename(made, file)) {
            fail(u"Can't write to "_s + folder());
            return;
        }
        saved({{u"file"_s, file}, {u"bytes"_s, QFileInfo(file).size()}});
        return;
    }
    if (!ok) {
        tryAgain(u"The download was interrupted"_s);
        return;
    }
    if (m_step == Video && !m_source.video.audio.isEmpty()) {
        m_step = Audio;
        fetch();
        return;
    }
    merge();
}

void Downloads::merge()
{
    m_step = Merging;
    const bool audio = !m_source.video.audio.isEmpty(), subs = !m_source.subtitleFile.isEmpty();
    const bool dub = m_item[u"dub"_s].toBool();
    QStringList args{u"-nostdin"_s, u"-y"_s, u"-v"_s, u"error"_s, u"-i"_s, partial(u"video.ts"_s)};
    if (audio)
        args << u"-i"_s << partial(u"audio.ts"_s);
    if (subs)
        args << u"-i"_s << m_source.subtitleFile;
    args << u"-map"_s << u"0:v:0"_s << u"-map"_s << (audio ? u"1:a:0"_s : u"0:a:0"_s);
    if (subs)
        args << u"-map"_s << (audio ? u"2:s:0"_s : u"1:s:0"_s) << u"-c:s"_s << u"srt"_s << u"-metadata:s:s:0"_s
             << u"language=eng"_s << u"-disposition:s:0"_s << (dub ? u"0"_s : u"default"_s);
    args << u"-c:v"_s << u"copy"_s << u"-c:a"_s << u"copy"_s << partial(u"done.mkv"_s);
    m_process.start(Platform::program(u"ffmpeg"_s), args);
}
