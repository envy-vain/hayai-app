#pragma once
#include <QUrl>
#include <QVariant>

// Addresses and page layouts of the site. Everything that breaks when the site changes is here.
namespace Site {

const QString Home = QStringLiteral("https://miruro.cx");

struct WatchPage {
    QVariantMap media, sources;
    QVariantList episodes, seasons;
};

QString smallImage(QString url);
QVariantMap normalised(const QVariantMap &show);
QVariantList normalisedList(const QVariant &list);
QUrl searchUrl(const QString &query);
QUrl watchUrl(const QString &id, double episode);
bool understood(const QByteArray &html); // false when the site changed or sent an error page
QVariantList searchResults(const QByteArray &html);
WatchPage watchPage(const QByteArray &html);

} // namespace Site
