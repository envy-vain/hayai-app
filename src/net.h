#pragma once
#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <functional>

// One shared connection pool.
class Net : public QObject
{
    Q_OBJECT
public:
    using Reply = std::function<void(const QByteArray &body, bool ok)>;
    struct Origin {
        QString referer, origin;
    };

    static inline const QString UserAgent = QStringLiteral("Mozilla/5.0 (X11; Linux x86_64; rv:140.0) Gecko/20100101 Firefox/140.0");

    explicit Net(QObject *parent = nullptr);
    // Site pages are kept in memory, so going back or opening an episode twice costs no data.
    void page(const QUrl &url, Reply done, bool fresh = false);
    void get(const QUrl &url, const Origin &from, Reply done);
    void post(const QUrl &url, const QJsonObject &json, Reply done);

private:
    void send(const QUrl &url, const Origin &from, int timeoutMs, int retries, Reply done, const QByteArray &json = {});

    struct Cached {
        QByteArray body;
        qint64 at = 0;
    };
    QNetworkAccessManager m_nam;
    QHash<QUrl, Cached> m_pages;
    QHash<QUrl, QList<Reply>> m_waiting;
};
