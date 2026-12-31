import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window
    property string startSearch
    width: 1180
    height: 780
    minimumWidth: Theme.mobile ? 0 : 860
    minimumHeight: Theme.mobile ? 0 : 480
    visible: true
    title: "Hayai"
    color: Theme.background
    onClosing: Backend.windowClosed()
    // Phones in portrait: the choices go on their own row under the search.
    readonly property bool narrow: width < 600
    Binding { target: Theme; property: "side"; value: window.narrow ? 12 : 28 }
    Component.onCompleted: {
        if (!Theme.mobile) // a phone would open the keyboard
            search.forceActiveFocus()
        if (startSearch === "--continue") {
            if (Backend.continueWatching.length > 0) {
                const last = Backend.continueWatching[0]
                open(last)
                Backend.resume(last)
            }
        } else if (startSearch !== "") {
            search.text = startSearch
            submit()
        }
    }

    property string page: "home" // home, search, browse, show, shows, downloads
    property string backTo: "home"
    property string submitted // what the results belong to

    function submit() {
        delay.stop()
        const q = search.text.trim()
        submitted = q
        page = q === "" ? "home" : "search"
        Backend.search(q)
    }
    function open(show) {
        if (page !== "show")
            backTo = page // where Back returns to
        page = "show"
        Backend.openShow(show)
        showPage.forceActiveFocus()
    }
    property string surpriseFor // the page that asked; empty once answered
    function surprise(filters) {
        surpriseFor = page
        Backend.surprise(filters)
    }
    Connections {
        target: Backend
        function onSurprised(show) {
            if (window.surpriseFor === window.page) // not when something else was opened meanwhile
                window.open(show)
            window.surpriseFor = ""
        }
    }
    function back() {
        if (page === "browse" && browsePage.closeMenu())
            return
        if (page === "show") {
            page = backTo
        } else {
            search.clear()
            page = "home"
        }
        if (!Theme.mobile)
            search.forceActiveFocus()
    }

    // StandardKey.Back includes Android's Back key, which has its own rule below.
    Shortcut {
        sequences: Theme.mobile ? ["Escape"] : ["Escape", StandardKey.Back]
        onActivated: settings.opened ? settings.close() : window.back()
    }
    // Android's Back: on the home page it is left to Android, which closes the app.
    Shortcut {
        sequence: "Back"
        enabled: Theme.mobile && (window.page !== "home" || settings.opened)
        onActivated: settings.opened ? settings.close() : window.back()
    }
    Shortcut { sequences: ["Ctrl+F", "Ctrl+L", "/"]; onActivated: { search.forceActiveFocus(); search.selectAll() } }
    Shortcut { sequence: "Ctrl+Q"; onActivated: window.close() }
    // Search while typing, but only after a pause, so half-typed words cost no data.
    Timer { id: delay; interval: 450; onTriggered: window.submit() }

    // In the top row on a wide window, on a row of their own on a narrow one.
    component DubChoice: Segmented {
        options: [{ label: "Sub", value: false }, { label: "Dub", value: true }]
        value: Backend.dub
        onPicked: v => Backend.dub = v
    }
    component QualityChoice: Segmented {
        options: [360, 480, 720, 1080].map(q => ({ label: q + (window.narrow ? "" : "p"), value: q }))
        value: Backend.quality
        onPicked: v => Backend.quality = v
    }
    component DownloadsButton: PillButton {
        property bool compact: false // an arrow, or the percentage while saving
        leftPadding: compact ? 12 : 18
        rightPadding: leftPadding
        primary: window.page === "downloads"
        text: compact ? (Backend.downloadKey !== "" ? Math.round(Backend.downloadPercent) + "%" : "↓")
                      : Backend.downloadKey !== "" ? "Downloads " + Math.round(Backend.downloadPercent) + "%" : "Downloads"
        focusPolicy: Qt.NoFocus
        onClicked: window.page = "downloads"
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 16
            Layout.leftMargin: Theme.side
            Layout.rightMargin: Theme.side
            Layout.topMargin: window.narrow ? 10 : 16
            Layout.bottomMargin: window.narrow ? 8 : 16
            spacing: window.narrow ? 8 : 12
            PillButton {
                visible: window.page !== "home"
                text: "←"
                implicitWidth: 44
                leftPadding: 0
                rightPadding: 0
                focusPolicy: Qt.NoFocus
                onClicked: window.back()
            }
            TextField {
                id: search
                Layout.fillWidth: true
                implicitHeight: Theme.control
                leftPadding: 18
                rightPadding: 18
                placeholderText: "Search anime"
                placeholderTextColor: Theme.muted
                color: Theme.text
                selectionColor: Theme.accent
                selectedTextColor: Theme.ink
                font.pixelSize: 14
                verticalAlignment: TextInput.AlignVCenter
                background: Rectangle {
                    radius: height / 2
                    color: Theme.surface
                    border.width: search.activeFocus ? 1 : 0
                    border.color: Theme.accent
                }
                onTextEdited: text.trim().length === 0 || text.trim().length > 2 ? delay.restart() : delay.stop()
                onAccepted: {
                    if (window.page === "search" && text.trim() === window.submitted && !Backend.searching)
                        searchPage.openCurrent()
                    else
                        window.submit()
                }
                Keys.onDownPressed: if (window.page === "search") searchPage.forceActiveFocus()
            }
            DubChoice { visible: !window.narrow }
            QualityChoice { visible: !window.narrow }
            DownloadsButton { visible: !window.narrow && Backend.downloads.length > 0 }
            PillButton {
                id: settingsButton
                text: "Settings"
                focusPolicy: Qt.NoFocus
                onClicked: settings.opened ? settings.close() : settings.open()
                SettingsPopup {
                    id: settings
                    x: settingsButton.width - width
                    y: settingsButton.height + 8
                    margins: 8 // stays on a narrow screen
                    closePolicy: Popup.CloseOnPressOutsideParent
                }
            }
        }
        Flow {
            visible: window.narrow
            Layout.fillWidth: true
            Layout.leftMargin: Theme.side
            Layout.rightMargin: Theme.side
            Layout.bottomMargin: 10
            spacing: 8
            DubChoice {}
            QualityChoice {}
            DownloadsButton { compact: true; width: Math.max(implicitWidth, Theme.control); visible: Backend.downloads.length > 0 }
        }

        Rectangle {
            visible: Backend.error !== ""
            Layout.fillWidth: true
            Layout.leftMargin: Theme.side
            Layout.rightMargin: Theme.side
            Layout.bottomMargin: 8
            implicitHeight: Math.max(40, error.implicitHeight + 16)
            radius: Theme.radius
            color: "#3a2a2c"
            Text {
                id: error
                anchors.centerIn: parent
                width: parent.width - 24
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: Backend.error
                color: "#f0c8c8"
                font.pixelSize: 14
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            HomePage {
                anchors.fill: parent
                visible: window.page === "home"
                onOpened: show => window.open(show)
                onMyShows: window.page = "shows"
                onBrowse: window.page = "browse"
                // Without filters: anything people liked, not one of thousands of forgotten shorts.
                onSurprise: window.surprise({ dub: Backend.dub, score: "70" })
            }
            MyShowsPage { anchors.fill: parent; visible: window.page === "shows"; onOpened: show => window.open(show) }
            SearchPage { id: searchPage; anchors.fill: parent; visible: window.page === "search"; onOpened: show => window.open(show) }
            BrowsePage {
                id: browsePage
                anchors.fill: parent
                visible: window.page === "browse"
                onOpened: show => window.open(show)
                onSurprise: filters => window.surprise(filters)
            }
            DownloadsPage { anchors.fill: parent; visible: window.page === "downloads"; onOpened: show => window.open(show) }
            ShowPage { id: showPage; anchors.fill: parent; visible: window.page === "show"; onOpened: show => window.open(show) }
        }

        Rectangle {
            visible: Backend.playing.title !== undefined
            Layout.fillWidth: true
            implicitHeight: 60
            color: Theme.surface
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.side
                anchors.rightMargin: Theme.side
                Column {
                    Layout.fillWidth: true
                    Text {
                        width: parent.width
                        text: (Backend.playing.title ?? "") + "  ·  Episode " + (Backend.playing.episode ?? "")
                        color: Theme.text
                        font.pixelSize: 14
                        elide: Text.ElideRight
                    }
                    Text {
                        width: parent.width
                        text: [Backend.playing.status, Backend.playing.detail].filter(x => x).join("  ·  ")
                        color: Theme.muted
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }
                PillButton { text: "Stop"; focusPolicy: Qt.NoFocus; onClicked: Backend.stop() }
            }
        }
    }
}
