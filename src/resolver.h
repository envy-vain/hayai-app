#pragma once
#include "net.h"
#include <QUrl>
#include <QVariant>

struct Variant {
    QUrl url, audio;
    int height = 0;
    qint64 bandwidth = 0; // bits per second, 0 when unknown
};

struct Source {
    Variant video;
    Net::Origin from;
    QString server;
    QString subtitleFile; // empty when none could be loaded
    QVariantList skips;   // {kind, start, end}
    bool hls = true;
    bool burnedIn = false; // subtitles are part of the picture
};

// Turns the servers listed on a watch page into one playable stream.
class Resolver : public QObject
{
    Q_OBJECT
public:
    using Done = std::function<void(const Source &source, const QString &error)>;
    Resolver(Net *net, QObject *parent = nullptr) : QObject(parent), m_net(net) {}

    void resolve(const QVariantMap &sources, bool dub, int height, const QString &subtitleFile, Done done);

    // A server that just failed is only used again when nothing else is left.
    void avoid(const QUrl &video);
    bool avoided(const QUrl &video) const;

    // `language` ("ja", "en") picks the sound when a stream carries several.
    static QList<Variant> parsePlaylist(const QByteArray &text, const QUrl &url, const QString &language = {});
    static Variant pick(const QList<Variant> &variants, int height);
    // Makes a VTT, SRT or ASS file a VTT that every player reads; empty when it has no lines at all.
    // Some files spell animated text as thousands of flashes; this keeps the lines one can read.
    static QByteArray readableSubtitle(const QByteArray &file);
    // Sites mix the intro times of differently cut versions; only what all of them call intro is safe to skip.
    static QVariantMap agreedIntro(const QVariantList &skips);

private:
    struct Candidate {
        QUrl url;
        bool hls;
        Net::Origin from;
        QString server;
        int provider;
        QVariantList skips;
    };
    struct Subtitle {
        QUrl url;
        QList<Net::Origin> from; // origins its host may accept
        int provider;
        bool preferred;
    };
    struct Job;
    void tryTrack(std::shared_ptr<Job> job);
    void probe(std::shared_ptr<Job> job);
    void decide(std::shared_ptr<Job> job);
    void fetchSubtitle(std::shared_ptr<Job> job, Source source, int provider, QList<std::pair<QUrl, Net::Origin>> attempts);

    Net *m_net;
    QHash<QString, qint64> m_avoid; // host, until when
};
