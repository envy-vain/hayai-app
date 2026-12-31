#include "resolver.h"

#include <QDateTime>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

struct Resolver::Job {
    QVariantMap sources;
    QStringList tracks; // still to try, in order
    QString track;
    int height;
    QString subtitleFile;
    Done done;
    QList<Candidate> candidates;
    QList<Subtitle> subtitles;
    QList<std::pair<Candidate, Variant>> found;
    Source withoutSubtitle; // kept in case nothing better turns up
    Source withAss;         // used only when there is nothing better
    QByteArray assText;
    int next = 0, pending = 0, round = 0;
    bool exact = false, decided = false;
};

void Resolver::avoid(const QUrl &video)
{
    m_avoid[video.host()] = QDateTime::currentMSecsSinceEpoch() + 10 * 60 * 1000;
}

bool Resolver::avoided(const QUrl &video) const
{
    return m_avoid.value(video.host()) > QDateTime::currentMSecsSinceEpoch();
}

QList<Variant> Resolver::parsePlaylist(const QByteArray &text, const QUrl &url, const QString &language)
{
    static const QRegularExpression spoken(u"[:,]LANGUAGE=\"([^\"]+)\""_s);
    static const QRegularExpression resolution(u"RESOLUTION=\\d+x(\\d+)"_s);
    static const QRegularExpression bandwidth(u"(?:^|[:,])BANDWIDTH=(\\d+)"_s);
    static const QRegularExpression uri(u"URI=\"([^\"]+)\""_s);

    if (!text.contains("#EXTM3U"))
        return {};
    QList<Variant> out;
    QUrl audio;
    bool rightAudio = false, japanese = false;
    Variant current;
    bool expectUrl = false;
    const auto onTheWeb = [](const QUrl &u) { return u.scheme() == "https"_L1 || u.scheme() == "http"_L1; };
    for (const QString &raw : QString::fromUtf8(text).split(u'\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith("#EXT-X-MEDIA:"_L1) && line.contains("TYPE=AUDIO"_L1)) {
            const QString found = uri.match(line).captured(1), spokenIn = spoken.match(line).captured(1);
            const bool isJapanese = spokenIn.startsWith("ja"_L1) || spokenIn.startsWith("jp"_L1);
            const bool right = language == "ja"_L1 ? isJapanese : !language.isEmpty() && spokenIn.startsWith(language);
            japanese |= isJapanese;
            if (!found.isEmpty() && onTheWeb(url.resolved(QUrl(found))) && (audio.isEmpty() || (right && !rightAudio) || (!rightAudio && line.contains("DEFAULT=YES"_L1))))
                audio = url.resolved(QUrl(found));
            rightAudio |= right;
        } else if (line.startsWith("#EXT-X-STREAM-INF:"_L1)) {
            current = {};
            current.height = resolution.match(line).captured(1).toInt();
            current.bandwidth = bandwidth.match(line).captured(1).toLongLong();
            expectUrl = true;
        } else if (expectUrl && !line.isEmpty() && !line.startsWith(u'#')) {
            current.url = url.resolved(QUrl(line));
            if (onTheWeb(current.url))
                out.append(current);
            expectUrl = false;
        }
    }
    if (language == "en"_L1 && japanese && !rightAudio) // not a dub after all
        return {};
    for (Variant &v : out)
        v.audio = audio;
    if (out.isEmpty() && text.contains("#EXTINF"))
        out.append({url, {}, 0, 0});
    return out;
}

// Highest quality that does not exceed the wanted one, otherwise the smallest there is.
Variant Resolver::pick(const QList<Variant> &variants, int height)
{
    Variant best;
    for (const Variant &v : variants) {
        const bool fits = v.height <= height, bestFits = best.height <= height;
        if (best.url.isEmpty() || (fits && !bestFits) || (fits && v.height > best.height)
            || (!fits && !bestFits && v.height < best.height)
            || (v.height == best.height && v.bandwidth && v.bandwidth < best.bandwidth))
            best = v;
    }
    return best;
}

static bool isAss(const QByteArray &file) { return file.contains("[Events]"); }

// The spoken lines of an ASS file. Text placed somewhere on the picture is a sign, and would only pile up at the bottom.
static QString assToVtt(const QString &ass)
{
    static const QRegularExpression time(u"^(\\d+):(\\d\\d):(\\d\\d)\\.(\\d\\d)$"_s);
    static const QRegularExpression placed(u"\\\\(pos|move|p[1-9])"_s), codes(u"\\{[^}]*\\}"_s);
    const auto vttTime = [](const QString &s) {
        const auto m = time.match(s);
        return m.hasMatch() ? u"%1:%2:%3.%4"_s.arg(m.captured(1).rightJustified(2, u'0'), m.captured(2), m.captured(3), m.captured(4) + u'0') : QString();
    };
    QStringList fields, cues;
    for (const QString &line : QString(ass).remove(u'\r').section(u"[Events]"_s, 1).split(u'\n')) {
        if (line.startsWith("Format:"_L1)) {
            fields = line.mid(7).split(u',');
            for (QString &f : fields)
                f = f.trimmed();
        }
        const qsizetype start = fields.indexOf("Start"_L1), end = fields.indexOf("End"_L1), last = fields.size() - 1;
        if (!line.startsWith("Dialogue:"_L1) || start < 0 || end < 0)
            continue;
        const QStringList values = line.mid(9).split(u',');
        QString text = values.mid(last).join(u','); // the text comes last and may have commas
        if (values.size() <= last || text.contains(placed))
            continue;
        text = text.remove(codes).replace("\\N"_L1, "\n"_L1).replace("\\n"_L1, "\n"_L1).replace("\\h"_L1, " "_L1);
        text = text.replace(u'&', "&amp;"_L1).replace(u'<', "&lt;"_L1).replace(u'>', "&gt;"_L1);
        const QString from = vttTime(values[start].trimmed()), to = vttTime(values[end].trimmed());
        QStringList rows = text.split(u'\n', Qt::SkipEmptyParts);
        rows.removeIf([](const QString &r) { return r.trimmed().isEmpty(); }); // an empty row would end the cue
        const QString cue = from + u" --> "_s + to + u'\n' + rows.join(u'\n') + u'\n';
        if (!from.isEmpty() && !to.isEmpty() && !rows.isEmpty() && !cues.contains(cue)) // layers repeat a line
            cues.append(cue);
    }
    std::stable_sort(cues.begin(), cues.end(), [](const QString &a, const QString &b) { return a.left(12) < b.left(12); });
    return u"WEBVTT\n\n"_s + cues.join(u'\n');
}

QByteArray Resolver::readableSubtitle(const QByteArray &file)
{
    struct Cue {
        double from, to;
        QString settings, text;
    };
    static const QRegularExpression blank(u"\\n[ \\t]*\\n"_s);
    static const QRegularExpression timing(u"(?:(\\d+):)?(\\d+):(\\d+\\.\\d+)[ \\t]+-->[ \\t]+(?:(\\d+):)?(\\d+):(\\d+\\.\\d+)([^\\n]*)\\n?"_s);
    // Some files are really SRT: no first line, and commas in the times. Android's player reads only real VTT.
    static const QRegularExpression srtTime(u"(:\\d+),(\\d+[ \\t]+-->[ \\t]+[\\d:]+),(\\d+)"_s);
    static const QRegularExpression styling(u"\\{\\\\[^}\\n]*\\}"_s); // {\an8}
    QString vtt = QString::fromUtf8(file);
    if (isAss(file))
        vtt = assToVtt(vtt);
    vtt.replace(srtTime, u"\\1.\\2.\\3"_s).remove(styling);
    if (!vtt.startsWith("WEBVTT"_L1))
        vtt.prepend("WEBVTT\n\n"_L1);
    constexpr double Flash = 0.15; // seconds; nobody can read faster
    QList<Cue> cues;
    int flashes = 0;
    for (const QString &block : QString(vtt).remove(u'\r').split(blank)) {
        const auto m = timing.match(block);
        if (!m.hasMatch())
            continue;
        const auto at = [&](int i) { return m.captured(i).toInt() * 3600 + m.captured(i + 1).toInt() * 60 + m.captured(i + 2).toDouble(); };
        cues.append({at(1), at(4), m.captured(7), block.mid(m.capturedEnd()).trimmed()});
        flashes += cues.last().to - cues.last().from < Flash;
    }
    if (cues.isEmpty())
        return {};
    if (flashes * 10 < cues.size())
        return vtt.toUtf8(); // a normal file stays as it is

    // One text drawn frame by frame becomes one line again.
    QList<Cue> joined;
    QHash<QString, qsizetype> last;
    for (const Cue &c : std::as_const(cues)) {
        const auto it = last.constFind(c.text);
        if (it != last.cend() && c.from - joined[*it].to < 0.05) {
            joined[*it].to = qMax(joined[*it].to, c.to);
        } else {
            last[c.text] = joined.size();
            joined.append(c);
        }
    }
    // What still flashes, and the loose syllables of a song, only cover the picture.
    const auto junk = [&](const Cue &c) {
        if (c.to - c.from < Flash)
            return true;
        return !c.text.contains(QChar::Space) && !c.text.contains(u'\n')
            && std::count_if(joined.cbegin(), joined.cend(), [&](const Cue &o) { return o.from < c.to && c.from < o.to; }) > 3;
    };
    const auto time = [](double s) {
        const int ms = qRound(s * 1000);
        return u"%1:%2:%3.%4"_s.arg(ms / 3600000, 2, 10, '0'_L1).arg(ms / 60000 % 60, 2, 10, '0'_L1)
            .arg(ms / 1000 % 60, 2, 10, '0'_L1).arg(ms % 1000, 3, 10, '0'_L1);
    };
    QString out = u"WEBVTT\n"_s;
    for (const Cue &c : std::as_const(joined))
        if (!junk(c))
            out += u"\n"_s + time(c.from) + u" --> "_s + time(c.to) + c.settings + u'\n' + c.text + u'\n';
    return out.toUtf8();
}

QVariantMap Resolver::agreedIntro(const QVariantList &skips)
{
    QVariantMap out;
    double from = 0, to = std::numeric_limits<double>::max();
    for (const QVariant &v : skips) {
        const QVariantMap s = v.toMap();
        if (s.value(u"kind"_s) != "intro"_L1)
            continue;
        from = qMax(from, s.value(u"start"_s).toDouble());
        to = qMin(to, s.value(u"end"_s).toDouble());
        out = {{u"start"_s, from}, {u"end"_s, to}};
    }
    return from < to ? out : QVariantMap();
}

void Resolver::resolve(const QVariantMap &sources, bool dub, int height, const QString &subtitleFile, Done done)
{
    auto job = std::make_shared<Job>();
    job->sources = sources;
    job->tracks = dub ? QStringList{u"dub"_s} : QStringList{u"ssub"_s, u"sub"_s};
    job->height = height;
    job->subtitleFile = subtitleFile;
    job->done = std::move(done);
    tryTrack(job);
}

static bool save(const QString &path, const QByteArray &text)
{
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(text) == text.size() && file.commit();
}

void Resolver::tryTrack(std::shared_ptr<Job> job)
{
    if (job->tracks.isEmpty()) {
        if (!job->assText.isEmpty() && save(job->subtitleFile, job->assText)) {
            job->withAss.subtitleFile = job->subtitleFile;
            job->done(job->withAss, {});
            return;
        }
        const bool playable = !job->withoutSubtitle.video.url.isEmpty();
        job->done(job->withoutSubtitle, playable ? QString() : u"No working server for this episode"_s);
        return;
    }
    job->track = job->tracks.takeFirst();
    job->candidates.clear();
    job->subtitles.clear();
    job->found.clear();
    job->next = job->pending = 0;
    ++job->round;
    job->exact = job->decided = false;

    static const QRegularExpression english(u"^en(g|glish)?($|[-_ ])"_s, QRegularExpression::CaseInsensitiveOption);
    // These translate only signs and songs, which is right for a dub and nearly empty for a sub.
    static const QRegularExpression signsOnly(u"^(?!.*\\b(full|dialogue)\\b).*\\b(forced|signs)\\b"_s, QRegularExpression::CaseInsensitiveOption);
    for (const QVariant &t : job->sources.value(u"tracks"_s).toList()) {
        const QVariantMap track = t.toMap();
        if (track.value(u"track"_s) != job->track)
            continue;
        const QVariantList providers = track.value(u"providers"_s).toList();
        for (int p = 0; p < providers.size(); ++p) {
            const QVariantMap provider = providers[p].toMap();
            QList<Net::Origin> origins;
            for (const QVariant &s : provider.value(u"servers"_s).toList()) {
                const QVariantMap server = s.toMap(), headers = server.value(u"headers"_s).toMap();
                Net::Origin from{headers.value(u"Referer"_s).toString(), headers.value(u"Origin"_s).toString()};
                if (from.origin.isEmpty() && !from.referer.isEmpty())
                    from.origin = QUrl(from.referer).adjusted(QUrl::RemovePath | QUrl::RemoveQuery).toString();
                if (std::none_of(origins.cbegin(), origins.cend(), [&](auto &o) { return o.referer == from.referer; }))
                    origins.append(from);
                for (const QVariant &st : server.value(u"streams"_s).toList()) {
                    const QVariantMap stream = st.toMap();
                    const QUrl url(stream.value(u"url"_s).toString());
                    if (url.scheme() != "https"_L1)
                        continue;
                    job->candidates.append({url, stream.value(u"format"_s).toString().contains("hls"_L1), from,
                                            server.value(u"server"_s).toString(), p,
                                            provider.value(u"skipTimes"_s).toList()});
                }
            }
            for (const QVariant &s : provider.value(u"subtitles"_s).toList()) {
                const QVariantMap sub = s.toMap();
                const QUrl url(sub.value(u"file"_s).toString());
                if (job->track != "dub"_L1 && signsOnly.match(sub.value(u"label"_s).toString()).hasMatch())
                    continue;
                if (url.scheme() == "https"_L1
                    && (english.match(sub.value(u"language"_s).toString()).hasMatch()
                        || english.match(sub.value(u"label"_s).toString()).hasMatch()))
                    job->subtitles.append({url, origins, p, sub.value(u"default"_s).toBool()});
            }
        }
    }
    std::stable_partition(job->candidates.begin(), job->candidates.end(), [this](const Candidate &c) { return !avoided(c.url); });
    probe(job);
}

// Keeps four servers busy until one has the wanted quality, so a slow one holds nothing up.
void Resolver::probe(std::shared_ptr<Job> job)
{
    const int round = job->round;
    while (job->pending < 4 && job->next < job->candidates.size()) {
        const Candidate c = job->candidates[job->next++];
        if (!c.hls) {
            job->found.append({c, {c.url, {}, 0, 0}});
            continue;
        }
        ++job->pending;
        m_net->get(c.url, c.from, [=, this](const QByteArray &body, bool ok) {
            if (job->round != round || job->decided)
                return;
            --job->pending;
            const Variant v = ok ? pick(parsePlaylist(body, c.url, job->track == "dub"_L1 ? u"en"_s : u"ja"_s), job->height) : Variant();
            const auto decideIn = [&](int ms) {
                QTimer::singleShot(ms, this, [=, this] {
                    if (job->round == round && !job->decided)
                        decide(job);
                });
            };
            if (!v.url.isEmpty()) {
                job->found.append({c, v});
                if (job->found.size() == 1)
                    decideIn(3000); // never hold up the video for a perfect match
                if (v.height == job->height && !job->exact && !avoided(v.url)) {
                    job->exact = true;
                    decideIn(300); // give the others a moment to offer the same for less data
                }
            }
            if (!job->exact)
                probe(job);
            else if (job->pending == 0)
                decide(job);
        });
    }
    if (job->pending == 0)
        decide(job);
}

void Resolver::decide(std::shared_ptr<Job> job)
{
    job->decided = true;
    if (job->found.isEmpty()) {
        tryTrack(job);
        return;
    }
    // Closest quality first, then the one that needs the least data.
    const auto best = std::min_element(job->found.cbegin(), job->found.cend(), [&](const auto &a, const auto &b) {
        const auto key = [&](const Variant &v) {
            const int miss = (avoided(v.url) ? 20000 : 0) + (v.height == 0 ? 5000 : v.height > job->height ? 10000 + v.height : job->height - v.height);
            return std::pair(miss, v.bandwidth ? v.bandwidth : std::numeric_limits<qint64>::max());
        };
        return key(a.second) < key(b.second);
    });
    const Candidate &c = best->first;
    Source source{best->second, c.from, c.server, {}, c.skips, c.hls, job->track == "sub"_L1};
    if (source.burnedIn) {
        job->done(source, {});
        return;
    }

    // A subtitle host only answers its own site, so try the file next to the video first and then the
    // provider's other English files with each origin that might own them. Never another provider's:
    // its video may be cut differently, and then every line comes seconds too early or too late.
    const QString folder = c.url.adjusted(QUrl::RemoveFilename | QUrl::RemoveQuery).toString();
    QList<Subtitle> subs = job->subtitles;
    subs.removeIf([&](const Subtitle &s) { return s.provider != c.provider; });
    std::stable_sort(subs.begin(), subs.end(), [&](const Subtitle &a, const Subtitle &b) {
        const auto rank = [&](const Subtitle &s) {
            return (s.url.toString().startsWith(folder) ? 0 : 2) + (s.preferred ? 0 : 1);
        };
        return rank(a) < rank(b);
    });
    QList<std::pair<QUrl, Net::Origin>> attempts;
    for (const Subtitle &s : std::as_const(subs)) {
        attempts.append({s.url, c.from});
        for (const Net::Origin &o : s.from)
            if (o.referer != c.from.referer)
                attempts.append({s.url, o});
    }
    if (attempts.size() == 1)
        attempts.append(attempts.first()); // the only one, so a lost connection gets a second try
    fetchSubtitle(job, source, c.provider, attempts.mid(0, 12));
}

void Resolver::fetchSubtitle(std::shared_ptr<Job> job, Source source, int provider, QList<std::pair<QUrl, Net::Origin>> attempts)
{
    if (attempts.isEmpty()) {
        if (job->withoutSubtitle.video.url.isEmpty())
            job->withoutSubtitle = source;
        if (job->track == "dub"_L1) {
            job->tracks.clear();
            tryTrack(job);
            return;
        }
        // Another provider may have a video with subtitles that fit it.
        job->candidates.removeIf([&](const Candidate &c) { return c.provider == provider; });
        job->found.clear();
        job->next = job->pending = 0;
        ++job->round;
        job->exact = job->decided = false;
        probe(job);
        return;
    }
    const auto [url, from] = attempts.takeFirst();
    m_net->get(url, from, [=, this](const QByteArray &body, bool ok) {
        const QByteArray text = ok ? readableSubtitle(body) : QByteArray();
        if (isAss(body)) { // loses its signs and styling, so only when there is nothing else
            if (text.size() > job->assText.size()) {
                job->assText = text;
                job->withAss = source;
            }
            fetchSubtitle(job, source, provider, attempts);
        } else if (!text.isEmpty() && save(job->subtitleFile, text)) {
            Source ready = source;
            ready.subtitleFile = job->subtitleFile;
            job->done(ready, {});
        } else {
            fetchSubtitle(job, source, provider, attempts);
        }
    });
}
