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
// `filters`: genre, type, years ("2010-2019", "2020-" or "-1999"), status, score, sort, dub; all optional.
constexpr int PageSize = 24;
QUrl browseUrl(const QVariantMap &filters, int page);
QUrl watchUrl(const QString &id, double episode);
bool understood(const QByteArray &html); // false when the site changed or sent an error page
QVariantList searchResults(const QByteArray &html);
int resultCount(const QByteArray &html); // of all pages together
WatchPage watchPage(const QByteArray &html);

} // namespace Site
