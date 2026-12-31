#include "downloads.h"

#include <QDir>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <algorithm>

using namespace Qt::StringLiterals;

static QString safeName(QString name)
{
    name.replace(QRegularExpression(u"[\\x00-\\x1f/\\\\:*?\"<>|]+"_s), u" "_s);
    name = name.simplified();
    if (name.size() > 80) // Windows allows 260 characters for the whole path; the end tells seasons apart
        name = name.left(55).trimmed() + u' ' + name.right(24).trimmed();
    while (name.startsWith(u'.'))
        name.remove(0, 1);
    return name.isEmpty() ? u"Anime"_s : name;
}

QJsonDocument readSaved(const QString &path)
{
    QFile f(path);
    if (!f.exists())
        return {};
    if (f.open(QIODevice::ReadOnly))
        if (const auto json = QJsonDocument::fromJson(f.readAll()); !json.isNull())
            return json;
    f.close();
    QFile::remove(path + u".bad"_s);
    f.rename(path + u".bad"_s);
    return {};
}

Downloads::Downloads(Finder *finder, QObject *parent)
    : QObject(parent), m_finder(finder),
      m_file(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/downloads.json"_s)
{
    m_items = readSaved(m_file).array().toVariantList();
    for (QVariant &v : m_items) {
        QVariantMap m = v.toMap();
        if (m[u"state"_s] == "active"_L1)
            m[u"state"_s] = u"queued"_s;
        v = m;
    }
    // Videos deleted in the file manager are gone from the list too.
    m_items.removeIf([](const QVariant &v) {
        const QVariantMap m = v.toMap();
        return m[u"state"_s] == "done"_L1 && !QFile::exists(m[u"file"_s].toString());
    });
    for (QVariant &v : m_items)
        v = checkedSubtitles(v.toMap());

    setUpWork();
    QTimer::singleShot(0, this, &Downloads::next);
}

// Older versions saved subtitles that Android can't read, only the signs, or none without saying so.
QVariantMap Downloads::checkedSubtitles(QVariantMap m)
{
    if (m.value(u"state"_s) != "done"_L1 || m.contains(u"subs"_s) || m.value(u"folder"_s).toString().isEmpty()) // the desktop has them in the video
        return m;
    const QString path = m.value(u"subtitles"_s).toString();
    QByteArray text;
    if (QFile f(path); !path.isEmpty() && f.open(QIODevice::ReadOnly)) {
        const QByteArray old = f.readAll();
        f.close();
        text = Resolver::readableSubtitle(old);
        QSaveFile fixed(path);
        if (!text.isEmpty() && text != old && !(fixed.open(QIODevice::WriteOnly) && fixed.write(text) == text.size() && fixed.commit()))
            return m; // next time
    }
    const bool fine = m.value(u"dub"_s).toBool() || m.value(u"burnedIn"_s).toBool() || text.count("-->") >= 100;
    m[u"subs"_s] = fine ? QString() : m.contains(u"burnedIn"_s) && text.isEmpty() ? u"none"_s : u"unsure"_s;
    return m;
}

static bool hasVideo(const QVariantMap &m)
{
    const QString file = m[u"file"_s].toString();
    return !file.isEmpty() && QFile::exists(file);
}

Downloads::~Downloads()
{
    stopActive();
    store();
}

int Downloads::indexOf(const QString &key) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i].toMap().value(u"key"_s) == key)
            return i;
    return -1;
}

QVariantMap Downloads::find(const QString &showId, double episode, bool dub) const
{
    const int i = indexOf(u"%1/%2/%3"_s.arg(showId).arg(episode).arg(dub ? u"dub"_s : u"sub"_s));
    return i < 0 ? QVariantMap() : m_items[i].toMap();
}

void Downloads::set(const QString &key, const QVariantMap &values)
{
    const int i = indexOf(key);
    if (i < 0)
        return;
    QVariantMap m = m_items[i].toMap();
    m.insert(values);
    m_items[i] = m;
    if (key == m_key)
        m_item = m;
    store();
    emit changed();
}

void Downloads::store()
{
    QSaveFile f(m_file);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(QJsonArray::fromVariantList(m_items)).toJson());
        f.commit();
    }
}

void Downloads::add(const QVariantMap &show, const QList<double> &episodes, bool dub, int quality)
{
    QVariantMap slim = show;
    slim.remove(u"description"_s);
    const QString id = show.value(u"id"_s).toString();
    for (const double episode : episodes) {
        const QVariantMap old = find(id, episode, dub);
        if (!old.isEmpty()) {
            if (old[u"state"_s] == "failed"_L1)
                retry(old[u"key"_s].toString());
            continue;
        }
        m_items.append(QVariantMap{{u"key"_s, u"%1/%2/%3"_s.arg(id).arg(episode).arg(dub ? u"dub"_s : u"sub"_s)},
                                   {u"show"_s, slim}, {u"episode"_s, episode}, {u"dub"_s, dub},
                                   {u"quality"_s, quality}, {u"state"_s, u"queued"_s}});
    }
    store();
    emit changed();
    next();
}

void Downloads::retry(const QString &key)
{
    set(key, {{u"state"_s, u"queued"_s}, {u"error"_s, QString()}});
    next();
}

void Downloads::remove(const QString &key)
{
    const int i = indexOf(key);
    if (i < 0)
        return;
    const QVariantMap m = m_items[i].toMap();
    if (key == m_key)
        stopActive();
    if (m[u"state"_s] != "done"_L1 && hasVideo(m)) { // it was being saved again: the first one stays
        QDir(folder() + u"/.partial/"_s + safeName(key)).removeRecursively();
        set(key, {{u"state"_s, u"done"_s}});
        next();
        return;
    }
    m_items.removeAt(i);
    if (m[u"state"_s] == "done"_L1) {
        QFile::remove(m[u"file"_s].toString());
        if (const QString saved = m[u"folder"_s].toString(); !saved.isEmpty()) // Android keeps an episode as a folder
            QDir(saved).removeRecursively();
    } else
        QDir(folder() + u"/.partial/"_s + safeName(key)).removeRecursively();
    store();
    emit changed();
    next();
}

void Downloads::rename(const QString &oldId, const QVariantMap &show)
{
    QVariantMap slim = show;
    slim.remove(u"description"_s);
    const QString id = show.value(u"id"_s).toString();
    bool any = false;
    for (QVariant &v : m_items) {
        QVariantMap m = v.toMap();
        const double episode = m[u"episode"_s].toDouble();
        const bool dub = m[u"dub"_s].toBool();
        if (m[u"state"_s] != "done"_L1 || m[u"show"_s].toMap()[u"id"_s] != oldId || !find(id, episode, dub).isEmpty())
            continue;
        m[u"key"_s] = u"%1/%2/%3"_s.arg(id).arg(episode).arg(dub ? u"dub"_s : u"sub"_s);
        m[u"show"_s] = slim;
        v = m;
        any = true;
    }
    if (any) {
        store();
        emit changed();
    }
}

QString Downloads::partial(const QString &file) const
{
    return folder() + u"/.partial/"_s + safeName(m_key) + (file.isEmpty() ? QString() : u'/' + file);
}

void Downloads::stopActive()
{
    ++m_run;
    m_step = Idle;
    m_key.clear();
    stopWork();
}

void Downloads::next()
{
    if (!m_key.isEmpty())
        return;
    const auto it = std::find_if(m_items.cbegin(), m_items.cend(),
                                 [](const QVariant &v) { return v.toMap().value(u"state"_s) == "queued"_L1; });
    if (it == m_items.cend())
        return;
    m_item = it->toMap();
    m_key = m_item[u"key"_s].toString();
    m_tries = 0;
    m_percent = 0;
    m_speed.clear();
    set(m_key, {{u"state"_s, u"active"_s}});
    emit progressed();
    prepare();
}

void Downloads::prepare()
{
    const int run = ++m_run;
    m_source = {};
    if (!QDir().mkpath(partial())) {
        fail(u"Can't write to "_s + folder());
        return;
    }
    m_finder->find(m_item[u"show"_s].toMap(), m_item[u"episode"_s].toDouble(), m_item[u"dub"_s].toBool(),
                   m_item[u"quality"_s].toInt(), partial(u"sub.vtt"_s), m_tries > 0, [=, this](const Finder::Found &found) {
        if (run != m_run)
            return;
        if (!found.error.isEmpty()) {
            tryAgain(found.online ? found.error : u"No connection"_s);
            return;
        }
        m_source = found.source;
        // Half a file from one server can't be finished with another server's pieces.
        const QString from = m_source.video.url.adjusted(QUrl::RemoveQuery).toString();
        if (m_item[u"source"_s] != from)
            for (const QFileInfo &old : QDir(partial()).entryInfoList({u"video*"_s, u"audio*"_s}, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot))
                old.isDir() ? QDir(old.filePath()).removeRecursively() : QFile::remove(old.filePath());
        set(m_key, {{u"source"_s, from}, {u"skips"_s, m_source.skips}});
        m_step = Video;
        fetch();
    });
}

QString Downloads::target() const
{
    const QString title = safeName(m_item[u"show"_s].toMap()[u"title"_s].toString());
    const QString number = QString::number(m_item[u"episode"_s].toDouble());
    const QString path = u"%1/%2/%2 - E%3%4"_s.arg(folder(), title, number.size() < 2 ? u'0' + number : number,
                                                  m_item[u"dub"_s].toBool() ? u" (Dub)"_s : QString());
    for (const QVariant &v : m_items) // another show with the same title
        if (const QVariantMap m = v.toMap(); m[u"key"_s] != m_key && (m[u"file"_s] == path + u".mkv"_s || m[u"folder"_s] == path))
            return path + u" ["_s + safeName(m_item[u"show"_s].toMap()[u"id"_s].toString()) + u']';
    return path;
}

void Downloads::saved(const QVariantMap &files)
{
    QDir(partial()).removeRecursively();
    const QString key = m_key;
    m_step = Idle;
    m_key.clear();
    QVariantMap values = files;
    values[u"state"_s] = u"done"_s;
    values[u"subs"_s] = m_item[u"dub"_s].toBool() || m_source.burnedIn || !m_source.subtitleFile.isEmpty() ? QString() : u"none"_s;
    set(key, values);
    next();
}

// The pieces already saved are kept, so trying again only fetches what is missing.
void Downloads::tryAgain(const QString &why)
{
    if (++m_tries > 8) {
        fail(why);
        return;
    }
    if (m_tries % 3 == 0 && !m_source.video.url.isEmpty()) // new links next, from somewhere else
        m_finder->avoid(m_source.video.url);
    const bool sameLink = (m_step == Video || m_step == Audio) && m_tries % 3 != 0;
    if (m_step == Merging)
        for (const QString &name : QDir(partial()).entryList(QDir::Files))
            QFile::remove(partial(name));
    if (!sameLink)
        m_step = Idle;
    const int run = ++m_run;
    m_speed = u"waiting for the connection"_s;
    emit progressed();
    QTimer::singleShot(qMin(30, 2 << m_tries) * 1000, this, [=, this] {
        if (run == m_run)
            sameLink ? fetch() : prepare();
    });
}

void Downloads::fail(const QString &why)
{
    const QString key = m_key;
    ++m_run;
    m_step = Idle;
    m_key.clear();
    set(key, {{u"state"_s, hasVideo(m_item) ? u"done"_s : u"failed"_s}, {u"error"_s, why}});
    QTimer::singleShot(0, this, &Downloads::next);
}
