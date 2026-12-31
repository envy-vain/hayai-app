import QtQuick
import QtQuick.Controls

// Find something new by genre, type, year and so on.
GridView {
    id: root
    signal opened(var show)
    signal surprise(var filters)
    property bool started: false
    property var filters: ({})
    property var shows: []
    property int page: 0
    property bool more: false
    readonly property int columns: Math.max(1, Math.floor((width - Theme.side - 12) / 166))
    leftMargin: Theme.side
    bottomMargin: 28
    cellWidth: Math.floor((width - Theme.side - 16) / columns)
    cellHeight: 288
    clip: true
    reuseItems: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    onVisibleChanged: if (visible && !started) reload()
    onAtYEndChanged: loadMore()

    function reload() {
        started = true
        rows.clear()
        shows = []
        page = 0
        more = false
        Backend.browse(query(), 1)
    }
    function query() { return Object.assign({ dub: Backend.dub }, filters) }
    function set(key, value) {
        filters = Object.assign({}, filters, { [key]: value })
        reload()
    }
    function loadMore() {
        if (visible && more && atYEnd && !Backend.browsing)
            Backend.browse(query(), page + 1)
    }
    // True when a list was open, for the Back key.
    function closeMenu() {
        const open = headerItem.pills.find(p => p.opened)
        if (open)
            open.close()
        return open !== undefined
    }

    Connections {
        target: Backend
        function onBrowsed(shows, page, more) {
            if (page === 1)
                rows.clear()
            root.shows = page === 1 ? shows : root.shows.concat(shows)
            root.page = page
            root.more = more
            for (let i = rows.count; i < root.shows.length; ++i)
                rows.append({ n: i })
            Qt.callLater(root.loadMore) // a big window can have room for more
        }
        function onSettingsChanged() {
            if (root.started && root.dub !== Backend.dub) {
                root.dub = Backend.dub
                root.reload()
            }
        }
    }
    property bool dub: Backend.dub

    // A list that only grows keeps its place while scrolling.
    model: ListModel { id: rows }

    header: Item {
        readonly property var pills: [genre, type, year, status, score, sort]
        width: root.width - 2 * Theme.side
        height: bar.height + 18
        Flow {
            id: bar
            y: 4
            width: parent.width
            spacing: 8
            component Pill: FilterPill {
                property string key
                value: root.filters[key] ?? ""
                onPicked: v => root.set(key, v)
            }
            PillButton { text: "Surprise me"; focusPolicy: Qt.NoFocus; onClicked: root.surprise(root.query()) }
            Pill {
                id: genre
                key: "genre"
                name: "Genre"
                options: [{ label: "Any genre", value: "" }].concat(
                    ["Action", "Adventure", "Comedy", "Drama", "Fantasy", "Horror", "Isekai", "Mahou Shoujo", "Mecha", "Music", "Mystery",
                     "Psychological", "Romance", "Sci-Fi", "Slice of Life", "Sports", "Supernatural", "Thriller"].map(g => ({ label: g, value: g })))
            }
            Pill {
                id: type
                key: "type"
                name: "Type"
                options: [{ label: "Any type", value: "" }, { label: "Series", value: "TV" }, { label: "Movie", value: "MOVIE" },
                          { label: "Web series", value: "ONA" }, { label: "OVA", value: "OVA" }, { label: "Special", value: "SPECIAL" }]
            }
            Pill {
                id: year
                key: "years"
                name: "Year"
                options: [{ label: "Any year", value: "" }].concat(
                    [0, 1, 2, 3, 4].map(n => new Date().getFullYear() - n).map(y => ({ label: String(y), value: y + "-" + y })),
                    // Open ends: the site refuses years too far from today.
                    [{ label: "2020s", value: "2020-" }, { label: "2010s", value: "2010-2019" }, { label: "2000s", value: "2000-2009" },
                     { label: "Before 2000", value: "-1999" }])
            }
            Pill {
                id: status
                key: "status"
                name: "Status"
                options: [{ label: "Any status", value: "" }, { label: "Still airing", value: "RELEASING" }, { label: "Finished", value: "FINISHED" }]
            }
            Pill {
                id: score
                key: "score"
                name: "Rating"
                options: [{ label: "Any rating", value: "" }].concat([60, 70, 75, 80, 85].map(s => ({ label: s + "% and up", value: String(s) })))
            }
            Pill {
                id: sort
                key: "sort"
                name: "Most popular"
                options: [{ label: "Most popular", value: "" }, { label: "Best rated", value: "-score" }, { label: "Newest", value: "-season_year" },
                          { label: "A to Z", value: "title" }]
            }
            PillButton {
                visible: Object.values(root.filters).some(v => v !== "")
                text: "Clear"
                focusPolicy: Qt.NoFocus
                onClicked: { root.filters = {}; root.reload() }
            }
        }
    }

    delegate: Poster {
        required property int n
        show: root.shows[n] ?? {}
        caption: [show.year || "", show.format, show.count ? show.count + " ep" : ""].filter(x => x).join(" · ")
        badge: show.score ? show.score + "%" : ""
        onClicked: root.opened(show)
    }
    BusyIndicator { anchors.centerIn: parent; running: Backend.browsing && root.count === 0 }
    Text {
        anchors.centerIn: parent
        visible: root.page > 0 && root.count === 0 && !Backend.browsing && Backend.error === ""
        text: "Nothing matches. Try fewer filters."
        color: Theme.muted
        font.pixelSize: 15
    }
}
