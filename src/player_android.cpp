#include "player.h"

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QPointer>

using namespace Qt::StringLiterals;

// The screen is org.hayai.PlayerActivity (android/src). Java calls back on its own thread,
// so every call is passed on to the Qt thread.

static constexpr auto Activity = "org/hayai/PlayerActivity";
static QPointer<Player> instance;
static int media = 0; // the video last passed to load(); only touched on the Qt thread

// News about an older video (still queued when the next one was loaded) is dropped.
template <typename F>
static void later(int about, F f)
{
    if (Player *p = instance.data())
        QMetaObject::invokeMethod(p, [p, about, f] {
            if (about == 0 || about == media)
                f(p);
        }, Qt::QueuedConnection);
}
template <typename F>
static void later(F f) { later(0, f); }

static void onPosition(JNIEnv *, jclass, jint about, jdouble at, jdouble duration)
{
    later(about, [=](Player *p) { emit p->position(at, duration); });
}
static void onEnded(JNIEnv *, jclass, jint about) { later(about, [](Player *p) { emit p->finished(); }); }
static void onError(JNIEnv *, jclass, jint about) { later(about, [](Player *p) { emit p->failed(); }); }
static void onStep(JNIEnv *, jclass, jint by) { later([=](Player *p) { emit p->step(by); }); }
static void onClosed(JNIEnv *, jclass) { later([](Player *p) { emit p->closed(); }); }

Player::Player(QObject *parent) : QObject(parent)
{
    instance = this;
    connect(this, &Player::closed, this, [this] { m_running = false; }); // first, before anyone else hears it
    static const JNINativeMethod methods[] = {
        {"nativePosition", "(IDD)V", reinterpret_cast<void *>(onPosition)},
        {"nativeEnded", "(I)V", reinterpret_cast<void *>(onEnded)},
        {"nativeError", "(I)V", reinterpret_cast<void *>(onError)},
        {"nativeStep", "(I)V", reinterpret_cast<void *>(onStep)},
        {"nativeClosed", "()V", reinterpret_cast<void *>(onClosed)},
    };
    QJniEnvironment env;
    if (!env.registerNativeMethods(Activity, methods, int(std::size(methods))))
        qFatal("Can't connect to the player screen");
}

Player::~Player()
{
    if (m_running)
        quit();
}

bool Player::running() const { return m_running; }

void Player::show(bool preloadAll)
{
    if (m_running)
        return;
    m_running = true;
    QJniObject::callStaticMethod<void>(Activity, "open", "(Landroid/content/Context;Z)V",
                                       QNativeInterface::QAndroidApplication::context().object(), jboolean(preloadAll));
}

void Player::load(const Source &s, const QString &title, double start, bool showSubtitles)
{
    const auto text = [](const QString &v) { return QJniObject::fromString(v); };
    const auto url = [](const QUrl &u) { return u.isEmpty() ? QString() : u.toString(QUrl::FullyEncoded); };
    const QString subtitles = s.subtitleFile.isEmpty() ? QString() : QUrl::fromLocalFile(s.subtitleFile).toString(QUrl::FullyEncoded);
    media = QJniObject::callStaticMethod<jint>(
        Activity, "load",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ZLjava/lang/String;Ljava/lang/String;Ljava/lang/String;"
        "Ljava/lang/String;DZ)I",
        text(url(s.video.url)).object<jstring>(), text(url(s.video.audio)).object<jstring>(), text(subtitles).object<jstring>(),
        jboolean(s.hls), text(s.from.referer).object<jstring>(), text(s.from.origin).object<jstring>(),
        text(Net::UserAgent).object<jstring>(), text(title).object<jstring>(), jdouble(start), jboolean(showSubtitles));
}

void Player::seek(double to) { QJniObject::callStaticMethod<void>(Activity, "seek", "(D)V", jdouble(to)); }

void Player::message(const QString &text)
{
    QJniObject::callStaticMethod<void>(Activity, "message", "(Ljava/lang/String;)V", QJniObject::fromString(text).object<jstring>());
}

void Player::quit() { QJniObject::callStaticMethod<void>(Activity, "close", "()V"); }
