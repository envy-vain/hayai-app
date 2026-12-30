#pragma once
#include "net.h"
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QUrl>

class QNetworkReply;

// Saves one stream to a file without outside programs, for Android where yt-dlp can't run.
// An HLS playlist is fetched four pieces at a time; finished pieces are kept on disk,
// so a later try only fetches what is missing.
class HlsFetch : public QObject
{
    Q_OBJECT
public:
    explicit HlsFetch(QObject *parent = nullptr) : QObject(parent) {}

    // The pieces wait in `file`.parts until all of them are there. For HLS a playlist of the pieces
    // inside the finished file is written to `file`.m3u8, so the player can still seek by piece
    // and keep picture and separate sound in step.
    void start(const QUrl &url, bool hls, const Net::Origin &from, const QString &file);
    void stop();

    struct Playlist {
        QList<QUrl> pieces;
        QList<double> seconds; // of each piece
        QString error;
    };
    static Playlist parse(const QByteArray &text, const QUrl &url);
    // MPEG-TS without whatever a host put in front of it to disguise it; empty when it isn't TS.
    static QByteArray cleanTs(const QByteArray &piece);

signals:
    void progress(double percent, const QString &speed);
    void finished(const QString &error); // empty when the file is complete

private:
    QNetworkReply *get(const QUrl &url, qint64 from = 0);
    void retry(int tries, std::function<void()> again, const QString &why);
    void loadPlaylist(int tries);
    void fetchPiece(int index, int tries);
    void startPieces();
    void join();
    void fetchWhole(int tries);
    void report(double percent);
    void end(const QString &error);
    QString piecePath(int index) const;

    QNetworkAccessManager m_nam;
    QList<QNetworkReply *> m_replies;
    QUrl m_url;
    Net::Origin m_from;
    QString m_file;
    QList<QUrl> m_pieces;
    QList<double> m_seconds;
    QList<int> m_missing;
    int m_run = 0, m_done = 0, m_busy = 0;
    qint64 m_bytes = 0;
    QElapsedTimer m_clock;
};
