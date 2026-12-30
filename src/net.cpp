#include "net.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QTimer>

using namespace Qt::StringLiterals;

static constexpr qint64 PageLifetimeMs = 20 * 60 * 1000; // stream links in the pages expire

Net::Net(QObject *parent) : QObject(parent) {}

void Net::page(const QUrl &url, Reply done, bool fresh)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (const auto it = m_pages.constFind(url); !fresh && it != m_pages.cend() && now - it->at < PageLifetimeMs) {
        QTimer::singleShot(0, this, [done, body = it->body] { done(body, true); });
        return;
    }
    auto &waiting = m_waiting[url];
    waiting.append(std::move(done));
    if (waiting.size() > 1) // already on its way
        return;
    send(url, {}, 15000, 2, [this, url](const QByteArray &body, bool ok) {
        if (ok) {
            if (m_pages.size() > 60)
                m_pages.clear();
            m_pages[url] = {body, QDateTime::currentMSecsSinceEpoch()};
        }
        for (const auto &reply : m_waiting.take(url))
            reply(body, ok);
    });
}

void Net::get(const QUrl &url, const Origin &from, Reply done)
{
    send(url, from, 8000, 0, std::move(done));
}

void Net::post(const QUrl &url, const QJsonObject &json, Reply done)
{
    send(url, {}, 8000, 1, std::move(done), QJsonDocument(json).toJson(QJsonDocument::Compact));
}

void Net::send(const QUrl &url, const Origin &from, int timeoutMs, int retries, Reply done, const QByteArray &json)
{
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, UserAgent);
    if (!from.referer.isEmpty())
        req.setRawHeader("Referer", from.referer.toUtf8());
    if (!from.origin.isEmpty())
        req.setRawHeader("Origin", from.origin.toUtf8());
    req.setTransferTimeout(timeoutMs);
    if (!json.isEmpty())
        req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
    QNetworkReply *reply = json.isEmpty() ? m_nam.get(req) : m_nam.post(req, json);
    connect(reply, &QNetworkReply::finished, this, [=, this] {
        reply->deleteLater();
        const bool ok = reply->error() == QNetworkReply::NoError;
        if (!ok && retries > 0) {
            QTimer::singleShot(700, this, [=, this] { send(url, from, timeoutMs, retries - 1, done, json); });
            return;
        }
        done(ok ? reply->readAll() : QByteArray(), ok);
    });
}
