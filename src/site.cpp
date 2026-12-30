#include "site.h"

#include "jsdata.h"

#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace {

QString firstId(const QVariantMap &m, const QString &kind)
{
    for (const QString &key : {u"external_ids"_s, u"externalIds"_s})
        if (const auto ids = m.value(key).toMap().value(kind).toList(); !ids.isEmpty())
            return ids.first().toString();
    return {};
}

bool isAdult(const QVariantMap &m)
{
    return m.value(u"is_adult"_s).toBool() || m.value(u"isAdult"_s).toBool() || m.value(u"format"_s) == "HENTAI"_L1;
}

} // namespace

// Same picture, sized for a card instead of a poster on a wall.
QString Site::smallImage(QString url)
{
    return url.replace("/cover/large/"_L1, "/cover/medium/"_L1).replace("/t/p/original/"_L1, "/t/p/w300/"_L1);
}

// The site describes shows in four slightly different shapes; the UI only sees this one.
QVariantMap Site::normalised(const QVariantMap &m)
{
    const auto any = [&m](std::initializer_list<const char *> keys) {
        for (const char *k : keys)
            if (const QVariant v = m.value(QLatin1StringView(k)); v.isValid() && !v.isNull() && v.toString() != ""_L1)
                return v;
        return QVariant();
    };
    const QVariantMap title = m.value(u"title"_s).toMap(), images = m.value(u"coverImage"_s).toMap();
    const QVariantMap counts = any({"episode_counts"}).toMap().isEmpty() ? m.value(u"episodeCounts"_s).toMap()
                                                                         : m.value(u"episode_counts"_s).toMap();
    QString name = title.value(u"english"_s).toString();
    if (name.isEmpty())
        name = title.value(u"romaji"_s).toString();
    QString cover = any({"cover_url", "coverUrl", "image"}).toString();
    if (cover.isEmpty())
        cover = images.value(u"extraLarge"_s, images.value(u"large"_s)).toString();
    QString text = any({"description"}).toString();
    text.remove(QRegularExpression(u"<[^>]*>|\\(Source:[^)]*\\)"_s));
    text.replace(QRegularExpression(u"\\s*[\\r\\n]\\s*"_s), u"\n"_s);

    QVariantMap out{{u"id"_s, any({"animeId", "id"}).toString()},
                    {u"anilist"_s, firstId(m, u"anilist"_s)},
                    {u"title"_s, name},
                    {u"cover"_s, smallImage(cover)},
                    {u"year"_s, any({"season_year", "seasonYear", "year"}).toInt()},
                    {u"format"_s, any({"format"}).toString().replace(u'_', u' ')},
                    {u"score"_s, any({"average_score", "averageScore"}).toInt()},
                    {u"count"_s, any({"episode_count", "episodeCount", "episodes"}).toInt()},
                    {u"sub"_s, counts.value(u"sub"_s).toInt()},
                    {u"dub"_s, counts.value(u"dub"_s).toInt()},
                    {u"description"_s, text.trimmed()}};
    if (m.contains(u"track"_s))
        out[u"episode"_s] = m.value(u"episode"_s);
    if (m.contains(u"seasonNumber"_s)) {
        out[u"season"_s] = m.value(u"seasonNumber"_s).toInt();
        out[u"part"_s] = m.value(u"partNumber"_s).toInt();
    }
    return out;
}

QVariantList Site::normalisedList(const QVariant &list)
{
    QVariantList out;
    for (const QVariant &v : list.toList()) {
        const QVariantMap m = v.toMap();
        if (isAdult(m))
            continue;
        const QVariantMap n = normalised(m);
        if (!n[u"id"_s].toString().isEmpty() && !n[u"title"_s].toString().isEmpty())
            out.append(n);
    }
    return out;
}

QUrl Site::searchUrl(const QString &query)
{
    QUrl url(Home + u"/search"_s);
    url.setQuery(u"q="_s + QString::fromLatin1(QUrl::toPercentEncoding(query)));
    return url;
}

QUrl Site::watchUrl(const QString &id, double episode)
{
    return QUrl(u"%1/watch/%2/x?ep=%3"_s.arg(Home, id, QString::number(episode)));
}

bool Site::understood(const QByteArray &html)
{
    return !JsData::pageData(html).isEmpty();
}

QVariantList Site::searchResults(const QByteArray &html)
{
    for (const QVariant &v : JsData::pageData(html))
        if (const QVariantMap m = v.toMap(); m.contains(u"items"_s))
            return normalisedList(m.value(u"items"_s));
    return {};
}

Site::WatchPage Site::watchPage(const QByteArray &html)
{
    WatchPage p;
    for (const QVariant &v : JsData::pageData(html))
        if (const QVariantMap m = v.toMap(); m.contains(u"media"_s))
            p.media = m.value(u"media"_s).toMap();
    for (const QVariant &v : JsData::streamed(html)) {
        const QVariantMap m = v.toMap();
        if (m.contains(u"tracks"_s))
            p.sources = m;
        else if (m.contains(u"episodes"_s))
            p.episodes = m.value(u"episodes"_s).toList();
        else if (const QVariantList l = v.toList(); !l.isEmpty() && l.first().toMap().contains(u"seasonNumber"_s))
            p.seasons = normalisedList(l);
    }
    return p;
}
