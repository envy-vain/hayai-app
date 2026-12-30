#pragma once
#include "resolver.h"
#ifndef Q_OS_ANDROID
#include <QDir>
#include <QLocalSocket>
#include <QProcess>
#include <QTemporaryFile>
#endif

// Drives one mpv window over its JSON socket. The same window is reused for every episode.
// On Android it is a full-screen ExoPlayer screen instead (player_android.cpp).
class Player : public QObject
{
    Q_OBJECT
public:
    explicit Player(QObject *parent = nullptr);
    ~Player() override;

    bool running() const;
    void show(bool preloadAll); // opens the window right away, before the stream is known
    void load(const Source &source, const QString &title, double start, bool showSubtitles);
    void seek(double to);
    void message(const QString &text);
    void quit();

signals:
    void position(double seconds, double duration);
    void finished();
    void failed();
    void closed();
    void step(int by);
    void missing();

private:
#ifdef Q_OS_ANDROID
    bool m_running = false;
#else
    void command(const QJsonArray &args);
    void read();
    void connectSocket();

    QProcess m_mpv;
    QLocalSocket m_socket;
    QString m_path;
    QTemporaryFile m_together{QDir::tempPath() + QStringLiteral("/hayai-XXXXXX.m3u8")};
    QList<QByteArray> m_queued;
    double m_duration = 0;
#endif
};
