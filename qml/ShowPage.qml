import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

GridView {
    id: root
    signal opened(var show)
    readonly property var show: Backend.show
    readonly property int columns: Math.max(1, Math.floor((width - Theme.side - 12) / 210))
    readonly property bool narrow: width < 600
    readonly property int watched: Backend.episodes.filter(e => e.watched).length
    property bool revealed: false
    leftMargin: Theme.side
    bottomMargin: 28
    cellWidth: Math.floor((width - Theme.side - 16) / columns)
    cellHeight: Backend.hideSpoilers ? 60 : 168
    clip: true
    reuseItems: true
    boundsBehavior: Flickable.StopAtBounds
    model: Backend.episodes
    ScrollBar.vertical: ScrollBar { onPressedChanged: if (!pressed) root.place = root.contentY - root.originY }
    Keys.onReleased: place = contentY - originY
    Keys.onReturnPressed: Backend.play(Backend.resumeEpisode)

    // The list is replaced whenever progress changes, so put the page back where it was.
    readonly property string showId: show.id ?? ""
    property real place: 0
    onShowIdChanged: { revealed = false; place = 0 }
    onMovementEnded: place = contentY - originY
    onModelChanged: Qt.callLater(restore)
    onOriginYChanged: Qt.callLater(restore)
    function restore() {
        if (!moving)
            contentY = originY + place
    }

    header: Column {
        width: root.width - 2 * Theme.side
        spacing: 18
        topPadding: 12
        bottomPadding: 16
        RowLayout {
            width: parent.width
            spacing: root.narrow ? 14 : 24
            Rectangle {
                Layout.preferredWidth: root.narrow ? 110 : 170
                Layout.preferredHeight: root.narrow ? 156 : 240
                Layout.alignment: Qt.AlignTop
                radius: Theme.radius
                color: Theme.surface
                Image {
                    anchors.fill: parent
                    source: root.show.cover ?? ""
                    sourceSize.width: 230
                    asynchronous: true
                    fillMode: Image.PreserveAspectCrop
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: 10
                Text {
                    Layout.fillWidth: true
                    text: root.show.title ?? ""
                    color: Theme.text
                    font.pixelSize: root.narrow ? 20 : 26
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    color: Theme.muted
                    font.pixelSize: 13
                    wrapMode: root.narrow ? Text.Wrap : Text.NoWrap
                    text: [root.show.year || "", root.show.format, root.show.score ? root.show.score + "%" : "",
                           root.show.sub ? root.show.sub + " sub" : "", root.show.dub ? root.show.dub + " dub" : "no dub"]
                          .filter(x => x).join("  ·  ")
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 10
                    Layout.topMargin: 4
                    PillButton {
                        primary: true
                        enabled: root.count > 0
                        opacity: enabled ? 1 : 0.4
                        text: (Backend.resumeEpisode > 1 ? "Continue episode " : "Play episode ") + Backend.resumeEpisode
                        onClicked: Backend.play(Backend.resumeEpisode)
                    }
                    PillButton {
                        id: downloadButton
                        text: "Download"
                        enabled: root.count > 0
                        opacity: enabled ? 1 : 0.4
                        onClicked: chooser.opened ? chooser.close() : chooser.open()
                        DownloadPopup { id: chooser; y: downloadButton.height + 8; margins: 8 }
                    }
                    PillButton {
                        visible: Backend.continueWatching.some(e => e.id === root.show.id)
                        text: "Remove from list"
                        onClicked: Backend.forget(root.show.id)
                    }
                }
                Text {
                    readonly property bool shown: !Backend.hideSpoilers || root.revealed
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    visible: (root.show.description ?? "") !== ""
                    text: shown ? root.show.description : "Description hidden to avoid spoilers. " + (Theme.mobile ? "Tap" : "Click") + " to show."
                    color: shown ? Theme.text : Theme.muted
                    opacity: 0.85
                    font.pixelSize: 14
                    lineHeight: 1.25
                    wrapMode: Text.Wrap
                    maximumLineCount: 6
                    elide: Text.ElideRight
                    TapHandler { onTapped: root.revealed = true }
                }
            }
        }
        Column {
            visible: Backend.seasons.length > 1
            width: parent.width
            spacing: 8
            Text { text: "Watch order"; color: Theme.text; font.pixelSize: 16; font.weight: Font.DemiBold }
            Flow {
                width: parent.width
                spacing: 8
                Repeater {
                    model: Backend.seasons
                    PillButton {
                        required property var modelData
                        required property int index
                        primary: modelData.id === root.show.id
                        implicitHeight: 32
                        font.pixelSize: 13
                        text: (index + 1) + ".  " + modelData.title
                        onClicked: if (!primary) root.opened(modelData)
                    }
                }
            }
        }
        Row {
            visible: root.count > 0
            spacing: 14
            Text { id: heading; text: "Episodes"; color: Theme.text; font.pixelSize: 16; font.weight: Font.DemiBold }
            Rectangle {
                anchors.verticalCenter: heading.verticalCenter
                width: root.narrow ? 80 : 160
                height: 4
                radius: 2
                color: Theme.raised
                Rectangle { width: parent.width * root.watched / Math.max(1, root.count); height: 4; radius: 2; color: Theme.accent }
            }
            Text {
                anchors.verticalCenter: heading.verticalCenter
                text: root.watched + " of " + root.count + " watched"
                color: Theme.muted
                font.pixelSize: 13
            }
        }
    }

    delegate: ItemDelegate {
        id: episode
        required property var modelData
        readonly property bool current: Backend.playing.id === root.show.id && Backend.playing.episode === modelData.number
        width: root.cellWidth - 12
        height: root.cellHeight - 10
        padding: 0
        opacity: modelData.available ? 1 : 0.4
        onClicked: Backend.play(modelData.number)
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        background: Rectangle {
            radius: Theme.radius
            color: episode.hovered ? Theme.raised : Theme.surface
            border.width: episode.current || episode.visualFocus ? 2 : 0
            border.color: Theme.accent
        }
        contentItem: Item {
            Image {
                id: thumb
                visible: !Backend.hideSpoilers
                x: 2; y: 2
                width: parent.width - 4
                height: 108
                source: visible ? episode.modelData.image : ""
                sourceSize.width: 300
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
            }
            Column {
                anchors { left: parent.left; right: save.left; leftMargin: 12; rightMargin: 9 }
                y: thumb.visible ? 114 : (parent.height - height) / 2
                Text {
                    width: parent.width
                    text: "Episode " + episode.modelData.number + (episode.modelData.filler ? "  ·  filler" : "")
                          + (episode.modelData.available ? "" : "  ·  no dub")
                    color: Theme.text
                    font.pixelSize: 13
                    elide: Text.ElideRight
                }
                Text {
                    width: parent.width
                    visible: text !== ""
                    text: episode.modelData.title || (episode.current ? Backend.playing.status : "")
                    color: Theme.muted
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }
            Text {
                id: save
                readonly property string saved: episode.modelData.download
                anchors { right: mark.left; verticalCenter: mark.verticalCenter; rightMargin: 10 }
                visible: episode.modelData.available
                text: ({ "": "↓", queued: "Queued", active: Math.round(Backend.downloadPercent) + "%", done: "Saved", failed: "Failed" })[saved]
                color: saved === "failed" ? "#f0a8a8" : saved === "" ? Theme.muted : Theme.accent
                font.pixelSize: saved === "" ? 17 : 11
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                TapHandler {
                    margin: Theme.mobile ? 14 : 8
                    gesturePolicy: TapHandler.WithinBounds
                    onTapped: Backend.download(episode.modelData.number, episode.modelData.number)
                }
            }
            Rectangle {
                id: mark
                anchors { right: parent.right; bottom: parent.bottom; margins: 13 }
                width: 24
                height: 24
                radius: 12
                color: episode.modelData.watched ? Theme.accent : "transparent"
                border.width: episode.modelData.watched ? 0 : 1
                border.color: Theme.muted
                opacity: episode.modelData.watched ? 1 : 0.5
                Text {
                    anchors.centerIn: parent
                    visible: episode.modelData.watched
                    text: "✓"
                    color: Theme.ink
                    font.pixelSize: 13
                    font.weight: Font.Bold
                }
                TapHandler {
                    margin: Theme.mobile ? 10 : 0 // a finger is bigger than the circle
                    gesturePolicy: TapHandler.WithinBounds
                    onTapped: Backend.toggleWatched(episode.modelData.number)
                }
            }
        }
    }
    BusyIndicator { anchors.centerIn: parent; running: Backend.loadingShow && root.count === 0 }
}
