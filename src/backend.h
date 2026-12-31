#pragma once
#include "downloads.h"
#include "net.h"
#include "player.h"
#include "resolver.h"
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <functional>

class Backend : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QVariantList continueWatching READ continueWatching NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList library READ library NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList latest READ latest NOTIFY homeChanged)
    Q_PROPERTY(QVariantList popular READ popular NOTIFY homeChanged)
    Q_PROPERTY(QVariantList results MEMBER m_results NOTIFY resultsChanged)
    Q_PROPERTY(bool searching MEMBER m_searching NOTIFY resultsChanged)
    Q_PROPERTY(bool browsing MEMBER m_browsing NOTIFY browsingChanged)
    Q_PROPERTY(QVariantMap show MEMBER m_show NOTIFY showChanged)
    Q_PROPERTY(QVariantList episodes READ episodes NOTIFY episodesChanged)
    Q_PROPERTY(QVariantList seasons MEMBER m_seasons NOTIFY showChanged)
    Q_PROPERTY(double resumeEpisode READ resumeEpisode NOTIFY episodesChanged)
    Q_PROPERTY(bool loadingShow MEMBER m_loadingShow NOTIFY showChanged)
    Q_PROPERTY(QVariantMap playing MEMBER m_playing NOTIFY playingChanged)
    Q_PROPERTY(QVariantList downloads READ downloads NOTIFY downloadsChanged)
    Q_PROPERTY(QString downloadKey READ downloadKey NOTIFY downloadProgress)
    Q_PROPERTY(double downloadPercent READ downloadPercent NOTIFY downloadProgress)
    Q_PROPERTY(QString downloadSpeed READ downloadSpeed NOTIFY downloadProgress)
    Q_PROPERTY(QString error MEMBER m_error NOTIFY errorChanged)

    Q_PROPERTY(bool dub READ dub WRITE setDub NOTIFY settingsChanged)
    Q_PROPERTY(int quality READ quality WRITE setQuality NOTIFY settingsChanged)
    Q_PROPERTY(bool skipIntros READ skipIntros WRITE setSkipIntros NOTIFY settingsChanged)
    Q_PROPERTY(bool autoNext READ autoNext WRITE setAutoNext NOTIFY settingsChanged)
    Q_PROPERTY(bool hideSpoilers READ hideSpoilers WRITE setHideSpoilers NOTIFY settingsChanged)
    Q_PROPERTY(bool preload READ preload WRITE setPreload NOTIFY settingsChanged)

public:
    explicit Backend(QObject *parent = nullptr);
    ~Backend() override;

    QVariantList continueWatching() const;
    QVariantList library() const; // everything ever watched, newest first
    QVariantList latest() const { return m_home.value(dub() ? QStringLiteral("dub") : QStringLiteral("sub")).toList(); }
    QVariantList popular() const { return m_home.value(QStringLiteral("popular")).toList(); }
    QVariantList episodes() const;
    double resumeEpisode() const;
    QVariantList downloads() const { return m_downloads.items(); }
    QString downloadKey() const { return m_downloads.activeKey(); }
    double downloadPercent() const { return m_downloads.percent(); }
    QString downloadSpeed() const { return m_downloads.speed(); }

    bool dub() const { return m_settings.value("dub", false).toBool(); }
    int quality() const { return m_settings.value("quality", 720).toInt(); }
    bool skipIntros() const { return m_settings.value("skipIntros", true).toBool(); }
    bool autoNext() const { return m_settings.value("autoNext", true).toBool(); }
    bool hideSpoilers() const { return m_settings.value("hideSpoilers", true).toBool(); }
    bool preload() const { return m_settings.value("preload", true).toBool(); }
    void setDub(bool v);
    void setQuality(int v);
    void setSkipIntros(bool v) { store("skipIntros", v); }
    void setAutoNext(bool v) { store("autoNext", v); }
    void setHideSpoilers(bool v);
    void setPreload(bool v) { store("preload", v); }

    Q_INVOKABLE void search(const QString &query);
    Q_INVOKABLE void browse(const QVariantMap &filters, int page); // answered by browsed(); see Site::browseUrl
    Q_INVOKABLE void surprise(const QVariantMap &filters); // answered by surprised() with something not watched yet
    Q_INVOKABLE void openShow(const QVariantMap &show);
    Q_INVOKABLE void play(double episode);
    Q_INVOKABLE void resume(const QVariantMap &show);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void toggleWatched(double episode);
    Q_INVOKABLE void forget(const QString &id);
    Q_INVOKABLE void windowClosed();
    Q_INVOKABLE void download(double from, double to); // of the open show, both included
    Q_INVOKABLE void removeDownload(const QString &key) { m_downloads.remove(key); }
    Q_INVOKABLE void retryDownload(const QString &key) { m_downloads.retry(key); }
    Q_INVOKABLE void playDownload(const QVariantMap &item);
    Q_INVOKABLE void openDownloadFolder();

signals:
    void libraryChanged();
    void homeChanged();
    void resultsChanged();
    void browsingChanged();
    void browsed(const QVariantList &shows, int page, bool more);
    void surprised(const QVariantMap &show);
    void showChanged();
    void episodesChanged();
    void playingChanged();
    void errorChanged();
    void settingsChanged();
    void downloadsChanged();
    void downloadProgress();

private:
    void store(const char *key, const QVariant &v);
    void setError(const QString &e);
    void setStatus(const QString &status, const QString &detail = {});
    void loadHome();
    void parseHome(const QByteArray &html);
    void setNowDub(bool v);
    void start(const QVariantMap &show, double episode, double from);
    void begin(const Source &source, double from);
    void onPosition(double at, double duration);
    void onFinished();
    void recover();
    double neighbour(int by) const;
    bool moreExist() const;
    double advance();
    void searchBackup();
    void fetchFiltered(const QVariantMap &filters, int page, std::function<void(const QVariantList &shows, int total)> done);
    void openFromBackup(const QString &id);
    void adopt(const QVariantList &shows);
    QVariantList downloadedEpisodes(const QString &id) const;
    QVariantMap entry(const QString &id) const { return m_library.value(id).toMap(); }
    void save(const QString &id, const QVariantMap &e);
    void writeLibrary();
    void importAniCli();
    void importNext(QStringList lines);

    Net m_net;
    Finder m_finder{&m_net};
    Downloads m_downloads{&m_finder};
    QUrl m_nowUrl;
    Player m_player;
    QSettings m_settings{QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + QStringLiteral("/settings.ini"),
                         QSettings::IniFormat};
    QTimer m_saveTimer;
    QString m_dataDir;

    QVariantMap m_library, m_home, m_show, m_playing;
    QVariantList m_results, m_seasons, m_episodes;
    QString m_error, m_query;
    int m_browse = 0; // counts requests, so only the last one is answered
    bool m_browsing = false;
    bool m_searching = false, m_loadingShow = false, m_windowClosed = false;

    // Episode in the player
    QVariantMap m_now;
    QVariantList m_nowEpisodes;
    bool m_nowDub = false; // what plays; a saved Dub episode also plays while the switch says Sub
    QVariantMap m_nowIntro;
    bool m_skipped = false;
    double m_nowEpisode = 0, m_position = 0, m_duration = 0, m_startAt = 0;
    int m_attempt = 0, m_retries = 0;
    bool m_nextFetched = false;
};
