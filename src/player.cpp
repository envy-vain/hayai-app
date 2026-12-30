#include "player.h"

#include "platform.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTimer>

using namespace Qt::StringLiterals;

Player::Player(QObject *parent) : QObject(parent)
{
#ifdef Q_OS_WIN
    m_path = u"\\\\.\\pipe\\hayai-mpv-%1"_s.arg(QCoreApplication::applicationPid()); // mpv's socket is a named pipe there
#else
    m_path = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
        + u"/hayai-mpv-%1.sock"_s.arg(QCoreApplication::applicationPid());
#endif
    Platform::setUp(m_mpv); // no stray video if the app dies
    m_mpv.setStandardOutputFile(QProcess::nullDevice());
    m_mpv.setStandardErrorFile(QProcess::nullDevice());
    connect(&m_mpv, &QProcess::finished, this, [this] {
        m_socket.abort();
        m_queued.clear();
        QFile::remove(m_path);
        emit closed();
    });
    connect(&m_mpv, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            emit missing();
    });
    connect(&m_socket, &QLocalSocket::readyRead, this, &Player::read);
    connect(&m_socket, &QLocalSocket::errorOccurred, this, [this] {
        QTimer::singleShot(30, this, &Player::connectSocket); // mpv hasn't opened it yet
    });
    connect(&m_socket, &QLocalSocket::connected, this, [this] {
        for (const QByteArray &line : std::exchange(m_queued, {}))
            m_socket.write(line);
    });
}

Player::~Player()
{
    disconnect(&m_mpv, nullptr, this, nullptr);
    if (running()) {
        m_mpv.terminate();
        m_mpv.waitForFinished(1500);
    }
}

bool Player::running() const { return m_mpv.state() != QProcess::NotRunning; }

void Player::connectSocket()
{
    if (running() && m_socket.state() == QLocalSocket::UnconnectedState)
        m_socket.connectToServer(m_path);
}

void Player::show(bool preloadAll)
{
    if (running())
        return;
    QStringList args{u"--idle=yes"_s, u"--force-window=immediate"_s, u"--keep-open=no"_s, u"--no-terminal"_s,
                     u"--title=${force-media-title:Hayai}"_s, u"--network-timeout=20"_s,
                     u"--tls-verify=yes"_s, // mpv before 0.42 accepts any certificate
                     u"--input-ipc-server="_s + m_path};
#ifdef Q_OS_LINUX
    // Some builds of older versions don't find the system's certificates by themselves.
    for (const QString &ca : {u"/etc/ssl/certs/ca-certificates.crt"_s, u"/etc/pki/tls/certs/ca-bundle.crt"_s, u"/etc/ssl/ca-bundle.pem"_s})
        if (QFile::exists(ca)) {
            args << u"--tls-ca-file="_s + ca;
            break;
        }
#endif
    if (!preloadAll)
        args << u"--cache-secs=90"_s;
    m_mpv.start(Platform::program(u"mpv"_s), args);
    command({u"observe_property"_s, 1, u"time-pos"_s});
    command({u"observe_property"_s, 2, u"duration"_s});
    command({u"keybind"_s, u"N"_s, u"script-message hayai-step 1"_s});
    command({u"keybind"_s, u"P"_s, u"script-message hayai-step -1"_s});
    QTimer::singleShot(40, this, &Player::connectSocket);
}

void Player::load(const Source &s, const QString &title, double start, bool showSubtitles)
{
    const auto set = [this](const QString &name, const QJsonValue &v) { command({u"set_property"_s, name, v}); };
    const auto list = [](const QString &v) { return v.isEmpty() ? QJsonArray() : QJsonArray{v}; };
    m_duration = 0;
    QString video = s.video.url.isLocalFile() ? s.video.url.toLocalFile() : s.video.url.toString(QUrl::FullyEncoded);
    QString audio = s.video.audio.toString(QUrl::FullyEncoded);
    if (s.hls && !audio.isEmpty() && m_together.open()) {
        // One playlist for both: as two files, mpv starts the sound seconds late after every seek.
        m_together.resize(0);
        m_together.write("#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID=\"audio\",NAME=\"Audio\",DEFAULT=YES,AUTOSELECT=YES,URI=\""
                         + audio.toUtf8() + "\"\n#EXT-X-STREAM-INF:BANDWIDTH=1000000,AUDIO=\"audio\"\n" + video.toUtf8() + '\n');
        m_together.close();
        video = m_together.fileName();
        audio.clear();
        // A playlist on disk may only open other files unless told otherwise.
        set(u"demuxer-lavf-o"_s, QJsonObject{{u"protocol_whitelist"_s, u"file,http,https,tcp,tls,crypto,data"_s}});
    } else {
        set(u"demuxer-lavf-o"_s, QJsonObject());
    }
    set(u"referrer"_s, s.from.referer);
    set(u"http-header-fields"_s, list(s.from.origin.isEmpty() ? QString() : u"Origin: "_s + s.from.origin));
    set(u"audio-files"_s, list(audio));
    set(u"sub-files"_s, list(s.subtitleFile));
    // Some hosts disguise their playlists, but forcing the format would also apply to the subtitle file.
    set(u"demuxer-lavf-format"_s, s.hls && s.subtitleFile.isEmpty() ? u"hls"_s : QString());
    set(u"sub-visibility"_s, showSubtitles);
    set(u"force-media-title"_s, title);
    set(u"start"_s, start > 0 ? QString::number(start, 'f', 1) : u"none"_s);
    command({u"loadfile"_s, video, u"replace"_s});
    set(u"pause"_s, false);
}

void Player::seek(double to) { command({u"seek"_s, to, u"absolute"_s}); }
void Player::message(const QString &text) { command({u"show-text"_s, text, 4000}); }
void Player::quit() { command({u"quit"_s}); }

void Player::command(const QJsonArray &args)
{
    const QByteArray line = QJsonDocument(QJsonObject{{u"command"_s, args}}).toJson(QJsonDocument::Compact) + '\n';
    if (m_socket.state() == QLocalSocket::ConnectedState)
        m_socket.write(line);
    else if (running())
        m_queued.append(line);
}

void Player::read()
{
    while (m_socket.canReadLine()) {
        const QJsonObject o = QJsonDocument::fromJson(m_socket.readLine()).object();
        const QString event = o[u"event"_s].toString();
        if (event == "property-change"_L1 && o[u"data"_s].isDouble()) {
            if (o[u"id"_s].toInt() == 2)
                m_duration = o[u"data"_s].toDouble();
            else if (m_duration > 0)
                emit position(o[u"data"_s].toDouble(), m_duration);
        } else if (event == "end-file"_L1) {
            const QString reason = o[u"reason"_s].toString();
            if (reason == "eof"_L1)
                emit finished();
            else if (reason == "error"_L1)
                emit failed();
        } else if (event == "client-message"_L1) {
            const QJsonArray a = o[u"args"_s].toArray();
            if (a.at(0).toString() == "hayai-step"_L1)
                emit step(a.at(1).toString().toInt());
        }
    }
}
