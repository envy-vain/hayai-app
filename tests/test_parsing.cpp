#include "jsdata.h"
#include "backup.h"
#include "hlsfetch.h"
#include "resolver.h"
#include "site.h"
#include <QtTest>

using namespace Qt::StringLiterals;

class TestParsing : public QObject
{
    Q_OBJECT
private slots:
    void readsSharedValues()
    {
        const QByteArray page = "x.resolve(4, () => (function(a,b,c){a.id='1';a.n=.5;b[0]={k:-2,q:'a\\'b\\u00e9'};"
                                "return [{list:[a,a,{v:void 0}],skips:b,t:c}]}({},[],true)))";
        const QVariantMap m = JsData::streamed(page).value(0).toMap();
        QCOMPARE(m["list"].toList().size(), 3);
        QCOMPARE(m["list"].toList()[1].toMap()["n"].toDouble(), 0.5);
        QCOMPARE(m["skips"].toList()[0].toMap()["k"].toDouble(), -2.0);
        QCOMPARE(m["skips"].toList()[0].toMap()["q"].toString(), QString::fromUtf8("a'bé"));
        QCOMPARE(m["t"].toBool(), true);
    }
    void readsWrappedPages()
    {
        const auto data = JsData::pageData("data:[null,(function(a,b){b.n=2;return {type:\"data\",data:{items:[{x:a,y:b}]},"
                                           "uses:{}}}(true,{})),{type:\"data\",data:{z:1}}]");
        QCOMPARE(data.size(), 2);
        const QVariantMap item = data[0].toMap()["items"].toList()[0].toMap();
        QCOMPARE(item["x"].toBool(), true);
        QCOMPARE(item["y"].toMap()["n"].toInt(), 2);
        QCOMPARE(data[1].toMap()["z"].toInt(), 1);
    }
    void asksForFilters()
    {
        QCOMPARE(Site::browseUrl({{"genre", "Slice of Life"}, {"years", "2010-2019"}, {"sort", "-score"}, {"dub", true}}, 3).toString(QUrl::FullyEncoded),
                 Site::Home + "/search?genres=Slice%20of%20Life&yearFrom=2010&yearTo=2019&sort=-score&tracks=dub&page=3");
        QCOMPARE(Site::browseUrl({{"genre", "Isekai"}, {"type", ""}}, 1).query(), QString("tags=Isekai&tracks=sub&page=1"));
        QCOMPARE(Site::browseUrl({{"years", "2020-"}}, 1).query(), QString("yearFrom=2020&tracks=sub&page=1"));
        QCOMPARE(Site::browseUrl({{"years", "-1999"}}, 1).query(), QString("yearTo=1999&tracks=sub&page=1"));
        QCOMPARE(Site::resultCount("a.resolve(1, () => [431]);b.resolve(2, () => [{x:1}])"), 431);
        QCOMPARE(Site::resultCount("a.resolve(1, () => [0])"), 0);
    }
    void survivesBrokenPages()
    {
        QVERIFY(JsData::pageData("return {type:\"data\",data:{}}").isEmpty());
        QVERIFY(JsData::streamed(".resolve(1, () => [{a:").isEmpty());
        QVERIFY(JsData::pageData("type:\"data\",data:" + QByteArray(5000, '[')).isEmpty());
        QVERIFY(JsData::pageData("type:\"data\",data:alert(1)").isEmpty());
        QCOMPARE(JsData::pageData("type:\"data\",data:{media:1,eps:__sveltekit_1.defer(4)}").size(), 1);
    }
    void picksQuality()
    {
        const QByteArray list = "#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,DEFAULT=YES,URI=\"a/en.m3u8\"\n"
                                "#EXT-X-STREAM-INF:AVERAGE-BANDWIDTH=1,BANDWIDTH=3000,RESOLUTION=1920x1080\n1080.m3u8\n"
                                "#EXT-X-STREAM-INF:BANDWIDTH=900,RESOLUTION=1280x720\r\n/x/720.m3u8\r\n"
                                "#EXT-X-STREAM-INF:BANDWIDTH=700,RESOLUTION=1280x720\n720b.m3u8\n";
        const auto v = Resolver::parsePlaylist(list, QUrl("https://h/d/master.m3u8"));
        QCOMPARE(v.size(), 3);
        QCOMPARE(v[0].bandwidth, 3000);
        QCOMPARE(v[1].url, QUrl("https://h/x/720.m3u8"));
        QCOMPARE(v[1].audio, QUrl("https://h/d/a/en.m3u8"));
        QCOMPARE(Resolver::pick(v, 720).bandwidth, 700);
        QCOMPARE(Resolver::pick(v, 1080).height, 1080);
        QCOMPARE(Resolver::pick(v, 480).height, 720);
        QCOMPARE(Resolver::pick(v, 4000).height, 1080);
    }
    void picksLanguage()
    {
        const QByteArray list = "#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,NAME=\"J\",DEFAULT=YES,LANGUAGE=\"jpn\",URI=\"ja\"\n";
        const QByteArray video = "#EXT-X-STREAM-INF:BANDWIDTH=1,RESOLUTION=1280x720\nv\n";
        const QByteArray english = "#EXT-X-MEDIA:TYPE=AUDIO,NAME=\"E\",LANGUAGE=\"eng\",URI=\"en\"\n";
        const QUrl url("https://h/m");
        QCOMPARE(Resolver::parsePlaylist(list + english + video, url, "en")[0].audio, QUrl("https://h/en"));
        QCOMPARE(Resolver::parsePlaylist(list + english + video, url, "ja")[0].audio, QUrl("https://h/ja"));
        QVERIFY(Resolver::parsePlaylist(list + video, url, "en").isEmpty()); // no dub in there
    }
    void cleansFlashingSubtitles()
    {
        const QByteArray normal = "WEBVTT\r\n\r\n00:01.000 --> 00:02.000 line:0%\r\nHello\r\n";
        QCOMPARE(Resolver::readableSubtitle(normal), normal);
        const QByteArray messy = "WEBVTT\n\n1\n00:00:03.830 --> 00:00:08.810\nHello <i>you</i>\nthere\n\n"
                                 "2\n00:03:28.200 --> 00:03:28.240\nA sign\n\n3\n00:03:28.240 --> 00:03:28.280\nA sign\n\n"
                                 "4\n00:03:28.280 --> 00:03:29.500\nA sign\n\n5\n00:03:28.300 --> 00:03:28.340\nru\n\n"
                                 "6\n00:03:28.400 --> 00:03:29.400\ngrow\n\n7\n00:03:28.400 --> 00:03:29.400\ning\n\n"
                                 "8\n00:03:28.400 --> 00:03:29.400\nces\n\n9\n01:00:00.000 --> 01:00:01.000\nCaptain!\n";
        QCOMPARE(Resolver::readableSubtitle(messy), "WEBVTT\n\n00:00:03.830 --> 00:00:08.810\nHello <i>you</i>\nthere\n"
                                                    "\n00:03:28.200 --> 00:03:29.500\nA sign\n\n01:00:00.000 --> 01:00:01.000\nCaptain!\n");
    }
    void readsSrtSubtitles()
    {
        const QByteArray srt = "\xEF\xBB\xBF" "1\r\n00:00:11,000 --> 00:00:13,500\r\n{\\an8}<i>Play dumb, 1,000 times.</i>\r\n\r\n"
                               "2\r\n00:00:14,000  -->  00:00:15,000\r\nBye\r\n";
        QCOMPARE(Resolver::readableSubtitle(srt), "WEBVTT\n\n1\r\n00:00:11.000 --> 00:00:13.500\r\n<i>Play dumb, 1,000 times.</i>\r\n\r\n"
                                                  "2\r\n00:00:14.000  -->  00:00:15.000\r\nBye\r\n");
        QVERIFY(Resolver::readableSubtitle("<html><!-- nothing --></html>").isEmpty());
    }
    void skipsOnlyTheAgreedIntro()
    {
        const auto skip = [](const char *kind, double start, double end) {
            return QVariant(QVariantMap{{"kind", kind}, {"start", start}, {"end", end}});
        };
        QCOMPARE(Resolver::agreedIntro({skip("outro", 1353, 1441), skip("intro", 200, 284)}), (QVariantMap{{"start", 200.0}, {"end", 284.0}}));
        QCOMPARE(Resolver::agreedIntro({skip("intro", 200, 284), skip("intro", 173.5, 263)}), (QVariantMap{{"start", 200.0}, {"end", 263.0}}));
        QVERIFY(Resolver::agreedIntro({skip("intro", 0, 90), skip("intro", 200, 284)}).isEmpty()); // can't tell
        QVERIFY(Resolver::agreedIntro({skip("outro", 1353, 1441)}).isEmpty());
    }
    void neverGuessesTheShow()
    {
        const auto show = [](const char *slug, const char *title, int year, const char *type = "tv") {
            return QVariant(QVariantMap{{"slug", slug}, {"title", title}, {"year", year}, {"type", type}});
        };
        const QVariantList found{show("s1", "Kaguya-sama wa Kokurasetai: Tensai", 2019), show("s2", "Kaguya-sama wa Kokurasetai? Tensai", 2020),
                                 show("film", "Your Name.", 2016, "movie"), show("part2", "Titan Final Season Part 2", 2022)};
        QCOMPARE(Backup::match(found, {"Kaguya-sama wa Kokurasetai: Tensai"}, {}, 2019, false), "s1");
        QCOMPARE(Backup::match(found, {"Kaguya-sama wa Kokurasetai: Tensai"}, {}, 2020, false), "s2");
        QCOMPARE(Backup::match(found, {"Kaguya-sama wa Kokurasetai: Tensai"}, {}, 0, false), ""); // can't tell
        QCOMPARE(Backup::match(found, {"Your Name"}, {}, 2016, true), "film");
        QCOMPARE(Backup::match(found, {"Your Name"}, {}, 2016, false), "");
        QCOMPARE(Backup::match(found, {"Titan Final Season"}, {}, 2021, false), "");
    }
    void readsAssSubtitles()
    {
        const QByteArray ass = "[Script Info]\r\nTitle: x\r\n[Events]\r\nFormat: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\r\n"
                               "Dialogue: 0,0:01:06.49,0:01:08.04,Default,,0,0,0,,{\\fad(1,0)}Well, you\\N\\N& me <3\r\n"
                               "Dialogue: 0,0:00:01.50,0:00:02.05,Default,,0,0,0,,{\\i1}First{\\i0}\r\n"
                               "Dialogue: 1,0:00:01.50,0:00:02.05,Default,,0,0,0,,First\r\n"
                               "Dialogue: 0,0:00:03.00,0:00:05.00,Sign,,0,0,0,,{\\pos(1,2)}A shop\r\n"
                               "Dialogue: 0,0:00:03.00,0:00:05.00,Sign,,0,0,0,,{\\p1}m 0 0 l 1 1\r\n"
                               "Comment: 0,0:00:03.00,0:00:05.00,Default,,0,0,0,,A note\r\n";
        QCOMPARE(Resolver::readableSubtitle(ass), "WEBVTT\n\n00:00:01.500 --> 00:00:02.050\nFirst\n\n"
                                                  "00:01:06.490 --> 00:01:08.040\nWell, you\n&amp; me &lt;3\n");
    }
    void readsBackupSubtitles()
    {
        const QByteArray page = "\"manifest\":[0,\"//h/m.m3u8\"],\"subtitles\":[1,[[0,{\"language\":[0,\"ja\"],\"name\":[0,\"Japanese\"],"
                                "\"src\":[0,\"//h/ja.vtt\"]}],[0,{\"format\":[0,\"srt\"],\"language\":[0,\"en\"],\"filename\":[0,\"a_en.srt\"],"
                                "\"name\":[0,\"English\"],\"source\":[0,\"b\"],\"src\":[0,\"//h/en.srt\"]}]]]";
        const QVariantList subs = Backup::playerSources(page, "ssub")["providers"].toList()[0].toMap()["subtitles"].toList();
        QCOMPARE(subs.size(), 2);
        QCOMPARE(subs[1].toMap()["language"], "en");
        QCOMPARE(subs[1].toMap()["file"], "https://h/en.srt");
    }
    void readsPiecesForAndroid()
    {
        const QUrl at(u"https://a.example/v/index.m3u8"_s);
        const auto list = HlsFetch::parse("#EXTM3U\n#EXT-X-TARGETDURATION:4\n#EXTINF:4.0,\nseg-0.jpg\n#EXTINF:4.0,\n"
                                          "//b.example/seg-1.html?x=1\n#EXT-X-ENDLIST\n", at);
        QVERIFY(list.error.isEmpty());
        QCOMPARE(list.pieces, (QList<QUrl>{QUrl(u"https://a.example/v/seg-0.jpg"_s), QUrl(u"https://b.example/seg-1.html?x=1"_s)}));
        QVERIFY(!HlsFetch::parse("#EXTM3U\n#EXT-X-KEY:METHOD=AES-128,URI=\"k\"\n#EXTINF:4,\na.ts\n", at).error.isEmpty());
        QVERIFY(!HlsFetch::parse("#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1\nv.m3u8\n", at).error.isEmpty());
        QVERIFY(!HlsFetch::parse("<html>", at).error.isEmpty());

        QByteArray ts(188 * 3, 'x');
        for (int i = 0; i < 3; ++i)
            ts[i * 188] = 0x47;
        QCOMPARE(HlsFetch::cleanTs(ts), ts);
        QCOMPARE(HlsFetch::cleanTs("\x89PNG fake header" + ts), ts); // disguised as a picture
        QVERIFY(HlsFetch::cleanTs("<html>error</html>").isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestParsing)
#include "test_parsing.moc"
