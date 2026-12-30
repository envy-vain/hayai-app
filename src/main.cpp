#include "platform.h"

#include <QGuiApplication>
#include <QIcon>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QQmlApplicationEngine>
#include <QQmlNetworkAccessManagerFactory>
#include <QQuickStyle>
#include <QStandardPaths>

namespace {

// Posters never change, so each one is downloaded once and then read from disk.
class ImageNetwork : public QNetworkAccessManager
{
public:
    explicit ImageNetwork(QObject *parent) : QNetworkAccessManager(parent)
    {
        auto *cache = new QNetworkDiskCache(this);
        cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/images"));
        cache->setMaximumCacheSize(150 * 1024 * 1024);
        setCache(cache);
    }

protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &request, QIODevice *data) override
    {
        QNetworkRequest r(request);
        r.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
        return QNetworkAccessManager::createRequest(op, r, data);
    }
};

class ImageNetworkFactory : public QQmlNetworkAccessManagerFactory
{
public:
    QNetworkAccessManager *create(QObject *parent) override { return new ImageNetwork(parent); }
};

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    if (!Platform::firstInstance())
        return 0;
    QCoreApplication::setApplicationName(QStringLiteral("hayai"));
    QCoreApplication::setApplicationVersion(QStringLiteral(HAYAI_VERSION));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Hayai"));
    QGuiApplication::setDesktopFileName(QStringLiteral("hayai"));
    QGuiApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("hayai")));
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    ImageNetworkFactory images; // must outlive the engine
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&images);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
                     Qt::QueuedConnection);
    engine.setInitialProperties({{QStringLiteral("startSearch"), app.arguments().mid(1).join(u' ')}});
    engine.loadFromModule("Hayai", "Main");
    return app.exec();
}
