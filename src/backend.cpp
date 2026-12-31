#include "backend.h"

#include "jsdata.h"
#include "site.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

using namespace Site;

static QString subtitleFile()
{
#ifdef Q_OS_WIN
    const auto place = QStandardPaths::TempLocation; // the runtime location is the home folder there
#else
    const auto place = QStandardPaths::RuntimeLocation;
#endif
    return QStandardPaths::writableLocation(place) + u"/hayai-%1.vtt"_s.arg(QCoreApplication::applicationPid());
}

Backend::Backend(QObject *parent) : QObject(parent)
{
    m_dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(m_dataDir);
    const QString lib = m_dataDir + u"/library.json"_s;
    if (!QFile::exists(lib))
        m_settings.setValue("importAniCli", 0); // how many lines are done
    m_library = readSaved(lib).object().toVariantMap();
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(3000);
    connect(&m_saveTimer, &QTimer::timeout, this, &Backend::writeLibrary);

    connect(&m_downloads, &Downloads::changed, this, [this] {
        emit downloadsChanged();
        emit episodesChanged();
        emit downloadProgress(); // the active download may have ended: downloadKey is read through it
    });
    connect(&m_downloads, &Downloads::progressed, this, &Backend::downloadProgress);
    connect(&m_player, &Player::position, this, &Backend::onPosition);
    connect(&m_player, &Player::finished, this, &Backend::onFinished);
    connect(&m_player, &Player::failed, this, [this] {
        if (m_playing.value(u"status"_s) == "Playing"_L1)
            recover();
    });
    connect(&m_player, &Player::step, this, [this](int by) {
        if (const double e = neighbour(by); e >= 0)
            start(m_now, e, 0);
        else
            m_player.message(by > 0 ? u"This is the last episode"_s : u"This is the first episode"_s);
    });
    connect(&m_player, &Player::missing, this, [this] {
        ++m_attempt;
        m_playing.clear();
        emit playingChanged();
        setError(u"mpv isn't installed"_s);
    });
    connect(&m_player, &Player::closed, this, [this] {
        ++m_attempt; // drop anything still being looked up
        if (m_duration > 0 && m_position > m_duration * 0.9) // closed during the credits
            advance();
        m_playing.clear();
        emit playingChanged();
        emit libraryChanged();
        emit episodesChanged();
        writeLibrary();
        if (m_windowClosed)
            QCoreApplication::quit();
    });

    // Last home page straight from disk, then a fresh one behind it.
    if (QFile f(m_dataDir + u"/home.json"_s); f.open(QIODevice::ReadOnly))
        m_home = QJsonDocument::fromJson(f.readAll()).object().toVariantMap();
    loadHome();
    if (m_settings.contains("importAniCli"))
        importAniCli();
}

Backend::~Backend()
{
    writeLibrary();
    QFile::remove(subtitleFile());
    QFile::remove(subtitleFile() + u".backup.vtt"_s);
}

// ---- settings

void Backend::store(const char *key, const QVariant &v)
{
    if (m_settings.value(key) == v)
        return;
    m_settings.setValue(key, v);
    emit settingsChanged();
}

void Backend::setDub(bool v)
{
    if (v == dub())
        return;
    store("dub", v);
    emit homeChanged();
    emit episodesChanged();
    if (!m_playing.isEmpty()) {
        setNowDub(v);
        start(m_now, m_nowEpisode, m_position);
    }
}

void Backend::setQuality(int v)
{
    if (v == quality())
        return;
    store("quality", v);
    if (!m_playing.isEmpty())
        start(m_now, m_nowEpisode, m_position);
}

void Backend::setHideSpoilers(bool v)
{
    store("hideSpoilers", v);
    emit episodesChanged();
}

void Backend::setError(const QString &e)
{
    m_error = e;
    emit errorChanged();
}

// ---- browsing

void Backend::loadHome()
{
    m_net.page(QUrl(Home + u"/"_s), [this](const QByteArray &html, bool ok) {
        if (ok)
            parseHome(html);
        else if (m_home.isEmpty())
            setError(u"Can't reach the main site. Search still works if you're online."_s);
    });
}

void Backend::parseHome(const QByteArray &html)
{
    QVariantMap home;
    for (const QVariant &v : JsData::streamed(html)) {
        const QVariantMap m = v.toMap();
        if (m.contains(u"airing"_s))
            home[u"popular"_s] = normalisedList(m.value(u"airing"_s));
        for (const QString &track : {u"sub"_s, u"dub"_s})
            if (m.contains(track))
                home[track] = normalisedList(m.value(track));
    }
    if (home.isEmpty())
        return;
    m_home = home;
    emit homeChanged();
    if (QSaveFile f(m_dataDir + u"/home.json"_s); f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(QJsonObject::fromVariantMap(home)).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

void Backend::search(const QString &query)
{
    m_query = query.simplified();
    if (m_query.isEmpty()) {
        m_results.clear();
        m_searching = false;
        emit resultsChanged();
        return;
    }
    m_searching = true;
    emit resultsChanged();
    auto answered = std::make_shared<bool>(false);
    QTimer::singleShot(m_finder.patience(), this, [this, answered, asked = m_query] {
        if (!*answered && asked == m_query)
            searchBackup();
    });
    m_net.page(searchUrl(m_query), [this, answered, asked = m_query](const QByteArray &html, bool ok) {
        *answered = true;
        if (asked != m_query)
            return;
        if (!ok || !understood(html)) {
            m_finder.setMainWorks(false);
            searchBackup();
            return;
        }
        m_finder.setMainWorks(true);
        m_searching = false;
        m_results = searchResults(html);
        adopt(m_results);
        setError({});
        if (m_home.isEmpty()) // it was offline when it started
            loadHome();
        emit resultsChanged();
    });
}

void Backend::fetchFiltered(const QVariantMap &filters, int page, std::function<void(const QVariantList &shows, int total)> done)
{
    const int request = ++m_browse;
    m_browsing = true;
    emit browsingChanged();
    m_net.page(browseUrl(filters, page), [=, this](const QByteArray &html, bool ok) {
        if (request != m_browse)
            return;
        m_browsing = false;
        emit browsingChanged();
        if (!ok || !understood(html)) {
            setError(u"Can't reach the main site, and filters only work there."_s);
            return;
        }
        setError({});
        const QVariantList shows = searchResults(html);
        adopt(shows);
        done(shows, resultCount(html));
    });
}

void Backend::browse(const QVariantMap &filters, int page)
{
    fetchFiltered(filters, page, [=, this](const QVariantList &shows, int total) {
        emit browsed(shows, page, page * PageSize < total);
    });
}

void Backend::surprise(const QVariantMap &filters)
{
    const auto pick = [this](QVariantList shows) {
        const auto isNew = [this](const QVariant &v) { return !m_library.contains(v.toMap().value(u"id"_s).toString()); };
        if (std::any_of(shows.cbegin(), shows.cend(), isNew))
            shows.removeIf([&](const QVariant &v) { return !isNew(v); });
        if (!shows.isEmpty())
            emit surprised(shows[QRandomGenerator::global()->bounded(shows.size())].toMap());
    };
    // The first page tells how many there are.
    fetchFiltered(filters, 1, [=, this](const QVariantList &first, int total) {
        const int page = 1 + QRandomGenerator::global()->bounded(qMax(1, (total + PageSize - 1) / PageSize));
        if (page == 1)
            pick(first);
        else
            fetchFiltered(filters, page, [=](const QVariantList &shows, int) { pick(shows.isEmpty() ? first : shows); });
    });
}

void Backend::searchBackup()
{
    m_finder.backup()->search(m_query, [this, asked = m_query](const QVariantList &shows, bool online) {
        if (asked != m_query || !m_searching)
            return;
        m_searching = false;
        m_results = shows;
        for (QVariant &v : m_results) // shows already in the library keep their progress
            for (const QVariant &known : std::as_const(m_library))
                if (known.toMap().value(u"anilist"_s) == v.toMap().value(u"anilist"_s))
                    v = known;
        setError(online ? u"The main site is down. Using the backup."_s : u"Search failed. Check your internet."_s);
        emit resultsChanged();
    });
}

// Shows found on the backup get their normal id, with all progress, once the main site is back.
void Backend::adopt(const QVariantList &shows)
{
    for (const QVariant &v : shows) {
        const QString id = v.toMap().value(u"id"_s).toString(), old = u"al:"_s + v.toMap().value(u"anilist"_s).toString();
        if (m_player.running() && m_now.value(u"id"_s) == old)
            continue;
        m_downloads.rename(old, v.toMap());
        if (!m_library.contains(old))
            continue;
        QVariantMap e = m_library.take(old).toMap();
        if (const QVariantMap known = entry(id); !known.isEmpty()) { // watched under both: the newer place, all ticks
            QVariantList watched = known.value(u"watched"_s).toList();
            for (const QVariant &n : e.value(u"watched"_s).toList())
                if (!watched.contains(n))
                    watched.append(n);
            if (known.value(u"updated"_s).toLongLong() > e.value(u"updated"_s).toLongLong())
                e = known;
            e[u"watched"_s] = watched;
        }
        e[u"id"_s] = id;
        save(id, e);
        emit libraryChanged();
    }
}

void Backend::openShow(const QVariantMap &show)
{
    const QString id = show.value(u"id"_s).toString();
    const bool same = m_show.value(u"id"_s) == id;
    m_show = show;
    if (!same) {
        m_episodes.clear();
        m_seasons.clear();
    }
    m_loadingShow = true;
    setError({});
    emit showChanged();
    emit episodesChanged();
    if (Backup::owns(id)) {
        openFromBackup(id);
        return;
    }
    QTimer::singleShot(m_finder.patience(), this, [this, id] {
        if (m_loadingShow && m_show.value(u"id"_s) == id)
            openFromBackup(id);
    });
    // Fetch the page of the episode that will most likely be played: it also holds the stream links.
    m_net.page(watchUrl(id, resumeEpisode()), [this, id](const QByteArray &html, bool) {
        if (m_show.value(u"id"_s) != id)
            return;
        if (watchPage(html).media.isEmpty()) {
            m_finder.setMainWorks(false);
            if (m_loadingShow)
                openFromBackup(id);
            return;
        }
        m_finder.setMainWorks(true);
        m_loadingShow = false;
        const WatchPage page = watchPage(html);
        const QVariantMap fresh = normalised(page.media);
        for (auto it = fresh.begin(); it != fresh.end(); ++it)
            if (it->toBool() || !m_show.contains(it.key()))
                m_show[it.key()] = *it;
        m_episodes = page.episodes;
        m_seasons = page.seasons;
        if (m_now.value(u"id"_s) == id && !m_episodes.isEmpty())
            m_nowEpisodes = m_episodes;
        setError(m_episodes.isEmpty() ? u"No episodes are out yet."_s : QString());
        emit showChanged();
        emit episodesChanged();
    });
}

void Backend::openFromBackup(const QString &id)
{
    m_finder.backup()->episodes(m_show, [this, id](const QVariantList &episodes, bool online) {
        if (m_show.value(u"id"_s) != id || !m_loadingShow)
            return;
        m_loadingShow = false;
        m_episodes = online ? episodes : downloadedEpisodes(id);
        if (online && !episodes.isEmpty() && m_now.value(u"id"_s) == id)
            m_nowEpisodes = episodes;
        if (online && !Backup::owns(id))
            setError(u"The main site is down. Using the backup."_s);
        else if (!online)
            setError(m_episodes.isEmpty() ? u"Couldn't load this show. Check your internet."_s
                                          : u"You're offline. Showing downloaded episodes."_s);
        emit showChanged();
        emit episodesChanged();
    });
}

QVariantList Backend::episodes() const
{
    const QVariantList watched = entry(m_show.value(u"id"_s).toString()).value(u"watched"_s).toList();
    const int dubbed = m_show.value(u"dub"_s).toInt();
    QVariantList out;
    for (const QVariant &v : m_episodes) {
        const QVariantMap e = v.toMap();
        const double number = e.value(u"number"_s).toDouble();
        const bool seen = watched.contains(QVariant(number));
        const bool hide = hideSpoilers() && !seen;
        out.append(QVariantMap{{u"number"_s, number},
                               {u"title"_s, hide ? QString() : e.value(u"title"_s).toString()},
                               {u"image"_s, hide ? QString() : smallImage(e.value(u"image"_s).toString())},
                               {u"filler"_s, e.value(u"filler"_s).toBool()},
                               {u"available"_s, !dub() || number <= dubbed},
                               {u"download"_s, m_downloads.find(m_show.value(u"id"_s).toString(), number, dub()).value(u"state"_s).toString()},
                               {u"watched"_s, seen}});
    }
    return out;
}

double Backend::resumeEpisode() const
{
    const QVariantMap e = entry(m_show.value(u"id"_s).toString());
    return e.isEmpty() || e.value(u"done"_s).toBool() ? 1 : e.value(u"episode"_s, 1).toDouble();
}

// ---- library

QVariantList Backend::continueWatching() const
{
    QVariantList out = library();
    out.removeIf([](const QVariant &v) {
        return v.toMap().value(u"done"_s).toBool() || v.toMap().value(u"hidden"_s).toBool();
    });
    return out;
}

QVariantList Backend::library() const
{
    QVariantList out = m_library.values();
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(u"updated"_s).toLongLong() > b.toMap().value(u"updated"_s).toLongLong();
    });
    return out;
}

void Backend::save(const QString &id, const QVariantMap &e)
{
    m_library[id] = e;
    if (!m_saveTimer.isActive())
        m_saveTimer.start();
}

void Backend::writeLibrary()
{
    m_saveTimer.stop();
    QSaveFile f(m_dataDir + u"/library.json"_s);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(QJsonObject::fromVariantMap(m_library)).toJson());
        f.commit();
    }
}

void Backend::forget(const QString &id)
{
    QVariantMap e = entry(id);
    if (e.value(u"watched"_s).toList().isEmpty()) {
        m_library.remove(id);
    } else { // keep the count of watched episodes
        e[u"hidden"_s] = true;
        m_library[id] = e;
    }
    writeLibrary();
    emit libraryChanged();
    emit episodesChanged();
}

void Backend::toggleWatched(double episode)
{
    const QString id = m_show.value(u"id"_s).toString();
    QVariantMap e = entry(id);
    if (e.isEmpty()) {
        e = m_show;
        e[u"episode"_s] = 1;
    }
    QVariantList watched = e.value(u"watched"_s).toList();
    if (!watched.removeOne(QVariant(episode)))
        watched.append(episode);
    e[u"watched"_s] = watched;
    // Continue from the first episode that isn't ticked, unless the show is playing right now.
    if (!m_player.running() || m_now.value(u"id"_s) != id) {
        const auto open = std::find_if(m_episodes.cbegin(), m_episodes.cend(), [&](const QVariant &v) {
            return !watched.contains(QVariant(v.toMap().value(u"number"_s).toDouble()));
        });
        e[u"done"_s] = open == m_episodes.cend();
        const double next = open == m_episodes.cend() ? episode : open->toMap().value(u"number"_s).toDouble();
        if (next != e.value(u"episode"_s).toDouble()) {
            e[u"episode"_s] = next;
            e[u"position"_s] = 0;
            e.remove(u"duration"_s);
        }
    }
    e[u"updated"_s] = QDateTime::currentMSecsSinceEpoch();
    save(id, e);
    emit libraryChanged();
    emit episodesChanged();
}

// ani-cli only stores "last episode opened" and the AniList id, so look each show up once.
void Backend::importAniCli()
{
    QString dir = qEnvironmentVariable("ANI_CLI_HIST_DIR");
    if (dir.isEmpty())
        dir = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/ani-cli"_s;
    QFile f(dir + u"/ani-hsts"_s);
    const QString text = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    importNext(text.split(u'\n', Qt::SkipEmptyParts).mid(m_settings.value("importAniCli").toInt()));
}

void Backend::importNext(QStringList lines)
{
    if (lines.isEmpty()) {
        m_settings.remove("importAniCli");
        return;
    }
    const QStringList parts = lines.takeFirst().split(u'\t');
    const auto handled = [this] { m_settings.setValue("importAniCli", m_settings.value("importAniCli").toInt() + 1); };
    if (parts.size() < 3 || !parts[1].startsWith("al:"_L1) || m_library.contains(parts[1])) {
        handled();
        importNext(lines);
        return;
    }
    const double episode = parts[0].toDouble();
    m_net.page(searchUrl(parts[2]), [=, this](const QByteArray &html, bool ok) {
        if (!ok || !understood(html))
            return; // offline, or the site is down: the rest is imported on the next start
        for (const QVariant &v : searchResults(html)) {
            QVariantMap e = v.toMap();
            const QString id = e.value(u"id"_s).toString();
            if (e.value(u"anilist"_s) != parts[1].mid(3) || m_library.contains(id))
                continue;
            const bool done = episode >= e.value(u"count"_s).toInt() && e.value(u"count"_s).toInt() > 0;
            QVariantList watched;
            for (double n = 1; n < episode + (done ? 1 : 0); ++n)
                watched.append(n);
            e.remove(u"description"_s);
            e.insert({{u"episode"_s, episode}, {u"watched"_s, watched}, {u"done"_s, done},
                      {u"updated"_s, QDateTime::currentMSecsSinceEpoch()}});
            save(id, e);
            emit libraryChanged();
            break;
        }
        handled();
        importNext(lines);
    });
}

// ---- playback

void Backend::setStatus(const QString &status, const QString &detail)
{
    m_playing = {{u"title"_s, m_now.value(u"title"_s)}, {u"cover"_s, m_now.value(u"cover"_s)},
                 {u"episode"_s, m_nowEpisode}, {u"status"_s, status}, {u"detail"_s, detail},
                 {u"id"_s, m_now.value(u"id"_s)}};
    emit playingChanged();
}

void Backend::setNowDub(bool v)
{
    if (v != m_nowDub)
        m_nowEpisodes.clear();
    m_nowDub = v;
}

void Backend::play(double episode)
{
    const QVariantMap e = entry(m_show.value(u"id"_s).toString());
    m_retries = 0;
    setNowDub(dub());
    start(m_show, episode, e.value(u"episode"_s).toDouble() == episode ? e.value(u"position"_s).toDouble() : 0);
}

void Backend::resume(const QVariantMap &show)
{
    openShow(show);
    play(resumeEpisode());
}

void Backend::stop()
{
    if (m_player.running())
        m_player.quit();
}

void Backend::start(const QVariantMap &show, double episode, double from)
{
    if (show.value(u"id"_s) != m_now.value(u"id"_s))
        m_nowEpisodes.clear();
    m_now = show;
    m_nowEpisode = episode;
    m_position = m_startAt = from;
    m_duration = 0;
    m_nextFetched = false;
    m_skipped = false;
    const int attempt = ++m_attempt;
    setError({});
    setStatus(u"Finding a server…"_s);
    m_player.show(preload());
    m_player.message(u"Loading episode %1…"_s.arg(episode));

    const QVariantMap saved = m_downloads.find(show.value(u"id"_s).toString(), episode, m_nowDub);
    if (const QString file = saved.value(u"file"_s).toString(); saved.value(u"state"_s) == "done"_L1 && QFile::exists(file)) {
        const QString id = show.value(u"id"_s).toString();
        const auto complete = [](const QVariantList &l) { return !l.isEmpty() && !l.first().toMap().contains(u"savedOnly"_s); };
        if (!complete(m_nowEpisodes))
            m_nowEpisodes = m_show.value(u"id"_s) == id && complete(m_episodes) ? m_episodes : downloadedEpisodes(id);
        Source source;
        source.video.url = QUrl::fromLocalFile(file);
        source.subtitleFile = saved.value(u"subtitles"_s).toString(); // Android keeps them beside the video
        source.server = u"Downloaded"_s;
        source.skips = saved.value(u"skips"_s).toList();
        source.hls = saved.value(u"hls"_s).toBool(); // Android saves a playlist of the pieces
        source.burnedIn = source.subtitleFile.isEmpty() && saved.value(u"subs"_s) != "none"_L1; // already inside the file
        begin(source, from);
        return;
    }

    m_finder.find(show, episode, m_nowDub, quality(), subtitleFile(), m_retries > 0, [=, this](const Finder::Found &found) {
        if (attempt != m_attempt)
            return;
        if (!found.episodes.isEmpty())
            m_nowEpisodes = found.episodes;
        else if (m_nowEpisodes.isEmpty() && m_show.value(u"id"_s) == show.value(u"id"_s))
            m_nowEpisodes = m_episodes;
        if (found.error.isEmpty()) {
            begin(found.source, from);
        } else if (!found.online) {
            recover();
        } else {
            m_player.quit();
            setError(m_nowDub && show.value(u"dub"_s).toDouble() < episode ? u"This episode has no dub yet. Try Sub."_s : found.error);
        }
    });
}

void Backend::begin(const Source &source, double from)
{
    m_nowIntro = Resolver::agreedIntro(source.skips);
    m_nowUrl = source.video.url;
    const QString id = m_now.value(u"id"_s).toString();
    QVariantMap e = entry(id);
    const QVariantList watched = e.value(u"watched"_s).toList();
    e = m_now;
    e.remove(u"description"_s);
    e.insert({{u"watched"_s, watched}, {u"episode"_s, m_nowEpisode}, {u"position"_s, from}, {u"done"_s, false}, {u"hidden"_s, false},
              {u"updated"_s, QDateTime::currentMSecsSinceEpoch()}});
    if (from <= 0)
        e.remove(u"duration"_s);
    save(id, e);
    emit libraryChanged();

    QStringList info;
    if (source.video.height)
        info << u"%1p"_s.arg(source.video.height);
    const bool missing = !m_nowDub && !source.burnedIn && source.subtitleFile.isEmpty();
    info << (m_nowDub ? u"Dub"_s : missing ? u"No subtitles found"_s : u"Sub"_s);
    if (source.video.bandwidth) {
        double minutes = 24;
        for (const QVariant &v : std::as_const(m_nowEpisodes))
            if (v.toMap().value(u"number"_s).toDouble() == m_nowEpisode && v.toMap().value(u"duration"_s).toDouble() > 0)
                minutes = v.toMap().value(u"duration"_s).toDouble() / 60;
        info << u"up to %1 MB"_s.arg(qRound(double(source.video.bandwidth) / 8e6 * minutes * 60));
    }
    info << source.server;
    setStatus(u"Playing"_s, info.join(u" · "_s));
    m_player.load(source, u"%1 – Episode %2"_s.arg(m_now.value(u"title"_s).toString()).arg(m_nowEpisode), from, !m_nowDub);
    if (missing)
        m_player.message(u"No subtitles found for this episode"_s);
}

void Backend::onPosition(double at, double duration)
{
    if (m_playing.value(u"status"_s) != "Playing"_L1)
        return;
    m_duration = duration;
    if (at > m_startAt + 30)
        m_retries = 0; // it recovered
    m_position = at;

    const double introEnd = m_nowIntro.value(u"end"_s).toDouble();
    if (skipIntros() && !m_skipped && at >= m_nowIntro.value(u"start"_s).toDouble() && at < introEnd - 3 && introEnd < duration) {
        m_skipped = true; // once, so rewinding into it still works
        m_player.seek(introEnd);
        m_player.message(u"Skipped intro"_s);
    }

    const QString id = m_now.value(u"id"_s).toString();
    QVariantMap e = entry(id);
    if (e.isEmpty())
        return;
    e[u"position"_s] = at;
    e[u"duration"_s] = duration;
    QVariantList watched = e.value(u"watched"_s).toList();
    if (at > duration * 0.9 && !watched.contains(QVariant(m_nowEpisode))) {
        watched.append(m_nowEpisode);
        e[u"watched"_s] = watched;
        const double next = neighbour(1);
        if (next < 0 && !moreExist())
            e[u"done"_s] = true;
        save(id, e);
        emit libraryChanged();
        emit episodesChanged();
    }
    save(id, e);

    // Have the next episode's links ready so it starts at once.
    if (autoNext() && !m_nextFetched && at > duration * 0.8) {
        m_nextFetched = true;
        if (const double next = neighbour(1); next >= 0 && !Backup::owns(id))
            m_net.page(watchUrl(id, next), [](const QByteArray &, bool) {});
    }
}

// The episode is over: the next one is where to continue. Returns it, or -1 after the last.
double Backend::advance()
{
    const QString id = m_now.value(u"id"_s).toString();
    const double next = neighbour(1);
    m_duration = 0;
    QVariantMap e = entry(id);
    if (e.isEmpty()) // removed from the list while it played
        return next;
    e[u"position"_s] = 0;
    e.remove(u"duration"_s);
    e[u"done"_s] = next < 0 && !moreExist();
    if (next >= 0)
        e[u"episode"_s] = next;
    else if (moreExist())
        e[u"episode"_s] = m_nowEpisode + 1;
    save(id, e);
    return next;
}

void Backend::onFinished()
{
    if (m_playing.value(u"status"_s) != "Playing"_L1) // the old video ended while the next one is looked up
        return;
    if (m_duration <= 0 || m_position < m_duration * 0.9) { // the stream was cut off, not finished
        recover();
        return;
    }
    const double next = advance();
    emit libraryChanged();
    emit episodesChanged();
    m_retries = 0;
    if (next >= 0 && autoNext())
        start(m_now, next, 0);
    else
        m_player.quit();
}

// Connection drops are normal here: get fresh links and carry on from the same second.
void Backend::recover()
{
    if (!m_player.running())
        return;
    if (++m_retries > 5) {
        m_player.quit();
        setError(u"The connection keeps dropping. Your place is saved."_s);
        return;
    }
    if (!m_nowUrl.isEmpty())
        m_finder.avoid(std::exchange(m_nowUrl, {}));
    const int attempt = ++m_attempt;
    setStatus(u"Connection lost, retrying…"_s);
    m_player.message(u"Connection lost, retrying…"_s);
    QTimer::singleShot(1500 * m_retries, this, [=, this] {
        if (attempt == m_attempt && m_player.running())
            start(m_now, m_nowEpisode, qMax(0.0, m_position - 2));
    });
}

double Backend::neighbour(int by) const
{
    for (int i = 0; i < m_nowEpisodes.size(); ++i)
        if (m_nowEpisodes[i].toMap().value(u"number"_s).toDouble() == m_nowEpisode)
            return i + by >= 0 && i + by < m_nowEpisodes.size() ? m_nowEpisodes[i + by].toMap().value(u"number"_s).toDouble() : -1;
    return -1;
}

// With only the saved episodes known, the last of those isn't the end of the show.
bool Backend::moreExist() const
{
    return !m_nowEpisodes.isEmpty() && m_nowEpisodes.first().toMap().contains(u"savedOnly"_s)
        && m_nowEpisode < m_now.value(u"count"_s).toDouble();
}

QVariantList Backend::downloadedEpisodes(const QString &id) const
{
    QVariantList out;
    for (const QVariant &v : m_downloads.items()) {
        const QVariantMap m = v.toMap();
        if (m.value(u"state"_s) == "done"_L1 && m.value(u"dub"_s).toBool() == m_nowDub
            && m.value(u"show"_s).toMap().value(u"id"_s) == id)
            out.append(QVariantMap{{u"number"_s, m.value(u"episode"_s)}, {u"savedOnly"_s, true}});
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(u"number"_s).toDouble() < b.toMap().value(u"number"_s).toDouble();
    });
    return out;
}

void Backend::download(double from, double to)
{
    QList<double> wanted;
    for (const QVariant &v : episodes())
        if (const QVariantMap e = v.toMap(); e[u"available"_s].toBool() && e[u"number"_s].toDouble() >= from && e[u"number"_s].toDouble() <= to)
            wanted.append(e[u"number"_s].toDouble());
    m_downloads.add(m_show, wanted, dub(), quality());
}

void Backend::playDownload(const QVariantMap &item)
{
    const QVariantMap show = item.value(u"show"_s).toMap(), e = entry(show.value(u"id"_s).toString());
    const double episode = item.value(u"episode"_s).toDouble();
    m_retries = 0;
    setNowDub(item.value(u"dub"_s).toBool()); // for this playback only, the Sub/Dub switch stays as it is
    start(show, episode, e.value(u"episode"_s).toDouble() == episode ? e.value(u"position"_s).toDouble() : 0);
}

void Backend::openDownloadFolder()
{
    QDir().mkpath(Downloads::folder());
    QDesktopServices::openUrl(QUrl::fromLocalFile(Downloads::folder()));
}

void Backend::windowClosed()
{
    m_windowClosed = true; // keep tracking progress until the video is closed too
    if (!m_player.running())
        QCoreApplication::quit();
}
