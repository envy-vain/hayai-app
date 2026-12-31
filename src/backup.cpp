#include "backup.h"

#include "site.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

static const QUrl AniList(u"https://graphql.anilist.co"_s);
static const QString Kaa = u"https://kaa.al/api/"_s;
static const QString Fields = u"id title{english romaji} synonyms seasonYear format episodes averageScore "
                              "coverImage{large} description nextAiringEpisode{episode}"_s;

static QString plain(QString title)
{
    static const QRegularExpression extra(u"\\([^)]*\\)|[^\\p{L}\\p{N}]+"_s);
    return title.toLower().remove(extra);
}

static int episodeCount(const QVariantMap &info)
{
    const int next = info.value(u"nextAiringEpisode"_s).toMap().value(u"episode"_s).toInt();
    return next > 0 ? next - 1 : info.value(u"episodes"_s).toInt();
}

void Backup::search(const QString &query, List done)
{
    const QJsonObject body{{u"query"_s, u"query($q:String){Page(perPage:30){media(search:$q,type:ANIME,isAdult:false,"
                                        "status_not:NOT_YET_RELEASED){"_s + Fields + u"}}}"_s},
                           {u"variables"_s, QJsonObject{{u"q"_s, query}}}};
    m_net->post(AniList, body, [=, this](const QByteArray &reply, bool ok) {
        QVariantList out;
        const QVariantMap data = QJsonDocument::fromJson(reply).object().toVariantMap().value(u"data"_s).toMap();
        for (const QVariant &v : data.value(u"Page"_s).toMap().value(u"media"_s).toList()) {
            const QVariantMap m = v.toMap();
            const QString id = m.value(u"id"_s).toString();
            m_info[id] = m;
            QVariantMap show = Site::normalised(m);
            const int count = episodeCount(m);
            show.insert({{u"id"_s, u"al:"_s + id}, {u"anilist"_s, id}, {u"count"_s, count}, {u"sub"_s, count}, {u"dub"_s, count}});
            out.append(show);
        }
        done(out, ok);
    });
}

void Backup::info(const QVariantMap &show, Map done)
{
    const QString id = show.value(u"anilist"_s).toString();
    if (id.isEmpty() || m_info.contains(id)) {
        done(m_info.value(id), true);
        return;
    }
    const QJsonObject body{{u"query"_s, u"query($id:Int){Media(id:$id){"_s + Fields + u"}}"_s},
                           {u"variables"_s, QJsonObject{{u"id"_s, id.toInt()}}}};
    m_net->post(AniList, body, [=, this](const QByteArray &reply, bool ok) {
        const QVariantMap data = QJsonDocument::fromJson(reply).object().toVariantMap().value(u"data"_s).toMap();
        const QVariantMap media = data.value(u"Media"_s).toMap();
        if (!media.isEmpty())
            m_info[id] = media;
        done(media, ok);
    });
}

void Backup::episodes(const QVariantMap &show, List done)
{
    info(show, [=](const QVariantMap &info, bool online) {
        const int count = info.isEmpty() ? show.value(u"count"_s).toInt() : episodeCount(info);
        QVariantList out;
        for (int n = 1; n <= count; ++n)
            out.append(QVariantMap{{u"number"_s, double(n)}});
        done(online ? out : QVariantList(), online);
    });
}

QString Backup::match(const QVariantList &results, const QStringList &titles, const QStringList &synonyms, int year, bool movie)
{
    const auto has = [](const QStringList &names, const QString &name) {
        return !name.isEmpty() && std::any_of(names.cbegin(), names.cend(), [&](const QString &n) { return plain(n) == name; });
    };
    QHash<QString, int> scores;
    for (const QVariant &v : results) {
        const QVariantMap m = v.toMap();
        const QString a = plain(m.value(u"title"_s).toString()), b = plain(m.value(u"title_en"_s).toString());
        const int off = year ? qAbs(m.value(u"year"_s).toInt() - year) : 0;
        const int name = has(titles, a) || has(titles, b) ? 3 : has(synonyms, a) || has(synonyms, b) ? 1 : 0;
        if (name && off <= 1 && (m.value(u"type"_s) == "movie"_L1) == movie)
            scores[m.value(u"slug"_s).toString()] = name + (off == 0 ? 1 : 0);
    }
    const auto best = std::max_element(scores.cbegin(), scores.cend());
    if (best == scores.cend() || std::count(scores.cbegin(), scores.cend(), *best) > 1)
        return {};
    return best.key();
}

void Backup::findShow(const QVariantMap &show, std::function<void(const QString &, bool)> done)
{
    const QString id = show.value(u"id"_s).toString();
    if (m_slugs.contains(id)) {
        done(m_slugs.value(id), true);
        return;
    }
    info(show, [=, this](const QVariantMap &info, bool) {
        const QVariantMap title = info.value(u"title"_s).toMap();
        QStringList titles{title.value(u"romaji"_s).toString(), title.value(u"english"_s).toString(), show.value(u"title"_s).toString()};
        titles.removeAll(QString());
        titles.removeDuplicates();
        const QStringList synonyms = info.value(u"synonyms"_s).toStringList();
        const int year = show.value(u"year"_s).toInt() ? show.value(u"year"_s).toInt() : info.value(u"seasonYear"_s).toInt();
        const bool movie = show.value(u"format"_s, info.value(u"format"_s)) == "MOVIE"_L1;

        struct Search { QVariantList results; int waiting; bool online = false; };
        auto all = std::make_shared<Search>();
        all->waiting = titles.size();
        if (titles.isEmpty())
            done({}, true);
        for (const QString &t : std::as_const(titles))
            m_net->post(QUrl(Kaa + u"search"_s), {{u"query"_s, t}}, [=, this](const QByteArray &reply, bool ok) {
                const QJsonDocument doc = QJsonDocument::fromJson(reply);
                all->results += (doc.isArray() ? doc.array() : doc.object().value("result"_L1).toArray()).toVariantList();
                all->online |= ok;
                if (--all->waiting > 0)
                    return;
                const QString slug = match(all->results, titles, synonyms, year, movie);
                if (!slug.isEmpty())
                    m_slugs[id] = slug;
                done(slug, all->online);
            });
    });
}

QVariantMap Backup::playerSources(const QByteArray &html, const QString &track)
{
    static const QRegularExpression manifest(u"\"manifest\":\\[0,\"([^\"]+\\.m3u8[^\"]*)\""_s);
    static const QRegularExpression subtitle(
        // Other fields may stand between these three.
        u"\"language\":\\[0,\"([^\"]*)\"\\](?:,\"\\w+\":\\[0,\"[^\"]*\"\\])*?,\"name\":\\[0,\"([^\"]*)\"\\]"
        u"(?:,\"\\w+\":\\[0,\"[^\"]*\"\\])*?,\"src\":\\[0,\"([^\"]+)\""_s);
    static const QRegularExpression scheme(u"^(https:)?/+"_s);
    const QString page = QString::fromUtf8(html).replace("&quot;"_L1, "\""_L1).replace("&amp;"_L1, "&"_L1);
    const QString url = manifest.match(page).captured(1);
    if (url.isEmpty())
        return {};
    QVariantList subtitles;
    for (auto it = subtitle.globalMatch(page); it.hasNext();) {
        const auto m = it.next();
        subtitles.append(QVariantMap{{u"language"_s, m.captured(1)}, {u"label"_s, m.captured(2)},
                                     {u"file"_s, m.captured(3).replace(scheme, u"https://"_s)}});
    }
    const QVariantMap stream{{u"url"_s, QString(url).replace(scheme, u"https://"_s)}, {u"format"_s, u"hls"_s}};
    const QVariantMap server{{u"server"_s, u"Backup site"_s}, {u"streams"_s, QVariantList{stream}},
                             {u"headers"_s, QVariantMap{{u"Referer"_s, u"https://krussdomi.com/"_s}}}};
    return {{u"track"_s, track},
            {u"providers"_s, QVariantList{QVariantMap{{u"servers"_s, QVariantList{server}}, {u"subtitles"_s, subtitles}}}}};
}

void Backup::sources(const QVariantMap &show, double episode, bool dub, Map done)
{
    findShow(show, [=, this](const QString &slug, bool online) {
        if (slug.isEmpty()) {
            done({}, online);
            return;
        }
        const QString base = Kaa + u"show/"_s + slug;
        const QUrl list(base + u"/episodes?ep=%1&lang=%2"_s.arg(episode).arg(dub ? u"en-US"_s : u"ja-JP"_s));
        m_net->get(list, {}, [=, this](const QByteArray &reply, bool ok) {
            QString id;
            for (const QVariant &v : QJsonDocument::fromJson(reply).object().value("result"_L1).toArray().toVariantList())
                if (const QVariantMap e = v.toMap(); e.value(u"episode_number"_s).toDouble() == episode)
                    id = u"ep-%1-%2"_s.arg(e.value(u"episode_string"_s, episode).toString(), e.value(u"slug"_s).toString());
            if (id.isEmpty()) {
                done({}, ok);
                return;
            }
            m_net->get(QUrl(base + u"/episode/"_s + id), {}, [=, this](const QByteArray &reply, bool ok) {
                const QJsonArray servers = QJsonDocument::fromJson(reply).object().value("servers"_L1).toArray();
                if (servers.isEmpty()) {
                    done({}, ok);
                    return;
                }
                auto tracks = std::make_shared<QVariantList>();
                auto waiting = std::make_shared<int>(servers.size());
                for (const QJsonValue &s : servers) {
                    const QUrl player(s.toObject().value("src"_L1).toString());
                    m_net->get(player, {u"https://kaa.al/"_s, {}}, [=](const QByteArray &html, bool) {
                        if (const QVariantMap t = playerSources(html, dub ? u"dub"_s : u"ssub"_s); !t.isEmpty())
                            tracks->append(t);
                        if (--*waiting == 0)
                            done(tracks->isEmpty() ? QVariantMap() : QVariantMap{{u"tracks"_s, *tracks}}, true);
                    });
                }
            });
        });
    });
}
