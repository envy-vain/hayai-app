#pragma once
#include "finder.h"
#include <QJsonDocument>
#include <QVariant>
#ifdef Q_OS_ANDROID
#include "hlsfetch.h"
#else
#include <QProcess>
#endif

// Reads a file of ours. A damaged one is kept as NAME.bad, because the next save would replace it.
QJsonDocument readSaved(const QString &path);

// Saves episodes one after another. The queue is stored on disk and half-finished
// episodes continue where they stopped, also after closing the app.
// The saving itself is per platform: yt-dlp and ffmpeg on the desktop (downloads_desktop.cpp),
// fetching the pieces in the app on Android (downloads_android.cpp).
class Downloads : public QObject
{
    Q_OBJECT
public:
    explicit Downloads(Finder *finder, QObject *parent = nullptr);
    ~Downloads() override;

    const QVariantList &items() const { return m_items; }
    QVariantMap find(const QString &showId, double episode, bool dub) const;
    void add(const QVariantMap &show, const QList<double> &episodes, bool dub, int quality);
    void retry(const QString &key); // also saves a finished one again
    void remove(const QString &key); // also deletes the saved video
    void next();
    void rename(const QString &oldId, const QVariantMap &show); // saved episodes of a show that got another id

    QString activeKey() const { return m_key; }
    double percent() const { return m_percent; }
    QString speed() const { return m_speed; }
    static QString folder();

signals:
    void changed();
    void progressed();

private:
    int indexOf(const QString &key) const;
    static QVariantMap checkedSubtitles(QVariantMap item);
    void set(const QString &key, const QVariantMap &values);
    void store();
    void prepare();
    void tryAgain(const QString &why);
    void fail(const QString &why);
    void stopActive();
    QString partial(const QString &file = {}) const;
    QString target() const; // where the finished episode goes, without the extension
    void saved(const QVariantMap &files);

    // Per platform
    void setUpWork();
    void stopWork();
    void fetch();
    void merge();
#ifdef Q_OS_ANDROID
    void fetched(const QString &error);
    void keepAwake(bool on);
    HlsFetch m_fetch;
#else
    void finishFetch(int exitCode);
    QProcess m_process;
#endif

    Finder *m_finder;
    QString m_file;
    QVariantList m_items; // key, show, episode, dub, quality, state, file, folder, hls, subtitles, skips, error, source,
                          // subs ("" fine, "none", "unsure": saved by an older version)

    // The one being saved
    QString m_key, m_speed;
    QVariantMap m_item;
    Source m_source;
    enum { Idle, Video, Audio, Merging } m_step = Idle;
    double m_percent = 0;
    int m_run = 0, m_tries = 0;
};
