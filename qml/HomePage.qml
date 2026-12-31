import QtQuick
import QtQuick.Controls

Flickable {
    id: root
    signal opened(var show)
    signal myShows()
    signal browse()
    signal surprise()
    readonly property int episodesWatched: Backend.library.reduce((sum, e) => sum + e.watched.length, 0)
    contentHeight: column.height + 40
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    component Heading: Text {
        color: Theme.text
        font.pixelSize: 18
        font.weight: Font.DemiBold
    }
    component Shelf: ListView {
        width: column.width
        height: 272
        orientation: ListView.Horizontal
        spacing: 16
        clip: true
        reuseItems: true
        boundsBehavior: Flickable.StopAtBounds
        WheelHandler { // sideways only, so the page keeps scrolling normally
            acceptedModifiers: Qt.ShiftModifier
            onWheel: e => parent.flick(e.angleDelta.y * 12, 0)
        }
    }

    Column {
        id: column
        x: Theme.side
        y: 12
        width: root.width - 2 * Theme.side
        spacing: 14

        Row {
            spacing: 8
            PillButton { text: "Find by genre, year…"; onClicked: root.browse() }
            PillButton { text: "Surprise me"; onClicked: root.surprise() }
        }
        Item {
            visible: Backend.library.length > 0
            width: parent.width
            height: 38
            Heading { text: "Continue watching"; visible: resumeShelf.visible; anchors.verticalCenter: parent.verticalCenter }
            PillButton {
                anchors.right: parent.right
                text: root.width < 600 ? "My shows" : "My shows  ·  " + root.episodesWatched + (root.episodesWatched === 1 ? " episode watched" : " episodes watched")
                onClicked: root.myShows()
            }
        }
        Shelf {
            id: resumeShelf
            visible: Backend.continueWatching.length > 0
            model: Backend.continueWatching
            delegate: Poster {
                id: card
                required property var modelData
                show: modelData
                badge: "EP " + modelData.episode
                progress: modelData.duration > 0 ? modelData.position / modelData.duration : 0
                caption: modelData.watched.length + (modelData.count > 0 ? " of " + modelData.count : "") + " watched"
                         + (modelData.duration > 0 ? " · " + Math.ceil((modelData.duration - modelData.position) / 60) + "m left" : "")
                onClicked: root.opened(modelData)
                Button {
                    x: parent.width - width - 8
                    y: 164
                    width: 40
                    height: 40
                    text: "▶"
                    onClicked: Backend.resume(card.modelData)
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    contentItem: Text {
                        text: "▶"
                        color: Theme.ink
                        font.pixelSize: 15
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle { radius: 20; color: Theme.accent }
                }
            }
        }

        Heading { text: Backend.dub ? "New dubbed episodes" : "New episodes"; visible: latestShelf.visible }
        Shelf {
            id: latestShelf
            visible: Backend.latest.length > 0
            model: Backend.latest
            delegate: Poster {
                required property var modelData
                show: modelData
                badge: "EP " + modelData.episode
                onClicked: root.opened(modelData)
            }
        }

        Heading { text: "Popular right now"; visible: popularShelf.visible }
        Shelf {
            id: popularShelf
            visible: Backend.popular.length > 0
            model: Backend.popular
            delegate: Poster {
                required property var modelData
                show: modelData
                badge: modelData.score ? modelData.score + "%" : ""
                onClicked: root.opened(modelData)
            }
        }
    }
    BusyIndicator {
        x: (root.width - width) / 2
        y: root.height / 2
        running: !latestShelf.visible && Backend.error === ""
    }
}
