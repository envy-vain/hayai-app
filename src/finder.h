#pragma once
#include "backup.h"
#include "resolver.h"

// Finds a playable video for an episode: the main site first, and the backup site when
// the main one is down, slow, or has nothing but servers that just failed.
class Finder : public QObject
{
    Q_OBJECT
public:
    struct Found {
        Source source;
        QVariantList episodes; // from the main site's page, empty when that wasn't used
        QString error;
        bool online = false;
    };
    using Done = std::function<void(const Found &found)>;
    explicit Finder(Net *net, QObject *parent = nullptr) : QObject(parent), m_net(net), m_resolver(net), m_backup(net) {}

    void find(const QVariantMap &show, double episode, bool dub, int height, const QString &subtitleFile, bool fresh, Done done);
    void avoid(const QUrl &video) { m_resolver.avoid(video); }

    Backup *backup() { return &m_backup; }
    // Milliseconds to wait for the main site before the backup is asked too.
    int patience() const;
    void setMainWorks(bool works);

private:
    Net *m_net;
    Resolver m_resolver;
    Backup m_backup;
    qint64 m_downUntil = 0;
};
