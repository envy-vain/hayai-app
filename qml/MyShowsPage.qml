import QtQuick
import QtQuick.Controls

// Everything watched so far, with how far each show got.
GridView {
    id: root
    signal opened(var show)
    readonly property int columns: Math.max(1, Math.floor((width - Theme.side - 12) / 166))
    leftMargin: Theme.side
    bottomMargin: 28
    cellWidth: Math.floor((width - Theme.side - 16) / columns)
    cellHeight: 288
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    model: Backend.library
    ScrollBar.vertical: ScrollBar {}

    header: Item {
        width: root.width - 2 * Theme.side
        height: 58
        Text {
            y: 12
            text: "My shows"
            color: Theme.text
            font.pixelSize: 18
            font.weight: Font.DemiBold
        }
        Text {
            anchors.right: parent.right
            y: 15
            text: root.model.filter(e => e.done).length + " finished  ·  "
                  + root.model.reduce((sum, e) => sum + e.watched.length, 0) + " episodes watched"
            color: Theme.muted
            font.pixelSize: 13
        }
    }
    delegate: Poster {
        required property var modelData
        show: modelData
        badge: modelData.done ? "Finished" : "EP " + modelData.episode
        progress: modelData.done ? 1 : modelData.count > 0 ? modelData.watched.length / modelData.count : 0
        caption: modelData.watched.length + (modelData.count > 0 ? " of " + modelData.count : "") + " watched"
        onClicked: root.opened(modelData)
    }
}
