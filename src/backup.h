#pragma once
#include "net.h"
#include <QVariant>

// A second, unrelated site for when the main one is down: AniList knows the shows and
// KickAssAnime has the videos. `online` tells a missing show from a missing connection.
class Backup
{
public:
    using List = std::function<void(const QVariantList &list, bool online)>;
    using Map = std::function<void(const QVariantMap &map, bool online)>;
    explicit Backup(Net *net) : m_net(net) {}

    static bool owns(const QString &id) { return id.startsWith(QLatin1StringView("al:")); }
    void search(const QString &query, List done);
    void episodes(const QVariantMap &show, List done);
    // The same layout as the main site's list of servers.
    void sources(const QVariantMap &show, double episode, bool dub, Map done);

    // Only a certain match counts: the wrong season would be worse than no video.
    static QString match(const QVariantList &results, const QStringList &titles, const QStringList &synonyms, int year,
                         bool movie);
    static QVariantMap playerSources(const QByteArray &html, const QString &track);

private:
    void info(const QVariantMap &show, Map done);
    void findShow(const QVariantMap &show, std::function<void(const QString &slug, bool online)> done);

    Net *m_net;
    QHash<QString, QVariantMap> m_info; // by AniList id
    QHash<QString, QString> m_slugs;    // by our show id
};
