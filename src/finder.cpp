#include "finder.h"

#include "site.h"

#include <QDateTime>
#include <QTimer>
#include <memory>

using namespace Qt::StringLiterals;

int Finder::patience() const
{
    return QDateTime::currentMSecsSinceEpoch() < m_downUntil ? 0 : 5000;
}

void Finder::setMainWorks(bool works)
{
    m_downUntil = works ? 0 : QDateTime::currentMSecsSinceEpoch() + 5 * 60 * 1000;
}

void Finder::find(const QVariantMap &show, double episode, bool dub, int height, const QString &subtitleFile, bool fresh, Done done)
{
    struct State {
        bool settled = false, asked = false, mainFailed = false, mainBroken = false, backupFailed = false;
        Found last; // plays, but something is wrong with it
        std::function<void()> askBackup, giveUp;
    };
    auto state = std::make_shared<State>();
    const auto settle = [state, done](const Found &found) {
        state->settled = true;
        // Later, because one of these may be what is running right now.
        QTimer::singleShot(0, [state] { state->askBackup = state->giveUp = nullptr; });
        done(found);
    };
    state->giveUp = [state = state.get(), settle] {
        if (state->mainFailed && state->backupFailed)
            settle(Found(state->last));
    };
    state->askBackup = [=, this, state = std::weak_ptr(state)] {
        const auto s = state.lock();
        if (!s || s->settled || std::exchange(s->asked, true))
            return;
        m_backup.sources(show, episode, dub, [=, this](const QVariantMap &sources, bool online) {
            if (s->settled)
                return;
            s->last.online |= online;
            // Its own file: the main site may still be writing the other one.
            m_resolver.resolve(sources, dub, height, subtitleFile + u".backup.vtt"_s, [=, this](const Source &source, const QString &error) {
                if (s->settled)
                    return;
                if (error.isEmpty()) {
                    if (s->mainBroken)
                        setMainWorks(false);
                    settle({source, {}, {}, true});
                    return;
                }
                s->backupFailed = true;
                s->giveUp();
            });
        });
    };

    const QString id = show.value(u"id"_s).toString();
    if (Backup::owns(id)) { // found on the backup, so the main site doesn't know this id
        state->mainFailed = true;
        state->last.error = u"No working server for this episode"_s;
        state->askBackup();
        return;
    }
    QTimer::singleShot(patience(), this, [state] {
        if (state->askBackup)
            state->askBackup();
    });
    m_net->page(Site::watchUrl(id, episode), [=, this](const QByteArray &html, bool ok) {
        if (state->settled)
            return;
        const Site::WatchPage page = Site::watchPage(html);
        state->last.online |= ok;
        state->mainBroken = page.media.isEmpty();
        if (!state->mainBroken)
            setMainWorks(true);
        m_resolver.resolve(page.sources, dub, height, subtitleFile, [=, this](const Source &source, const QString &error) {
            if (state->settled)
                return;
            const bool plays = error.isEmpty();
            const bool subtitled = dub || source.burnedIn || !source.subtitleFile.isEmpty();
            if (plays && subtitled && !m_resolver.avoided(source.video.url)) {
                settle({source, page.episodes, {}, true});
                return;
            }
            state->last = {source, page.episodes, error, state->last.online};
            state->mainFailed = true;
            state->askBackup();
            state->giveUp();
        });
    }, fresh);
}
