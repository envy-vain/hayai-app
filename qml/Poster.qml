import QtQuick
import QtQuick.Controls

// Cover with a title under it.
ItemDelegate {
    id: root
    property var show: ({})
    property string badge
    property string caption
    property real progress: 0
    width: 150
    height: 272
    padding: 0
    HoverHandler { cursorShape: Qt.PointingHandCursor }
    background: null
    contentItem: Column {
        spacing: 7
        Rectangle {
            width: parent.width
            height: 212
            radius: Theme.radius
            color: Theme.surface
            border.width: root.visualFocus || root.highlighted ? 2 : 0
            border.color: Theme.accent
            Image {
                anchors.fill: parent
                anchors.margins: root.visualFocus || root.highlighted ? 2 : 0
                source: root.show.cover ?? ""
                sourceSize.width: 230
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                opacity: status === Image.Ready ? (root.hovered ? 0.82 : 1) : 0
                Behavior on opacity { NumberAnimation { duration: 120 } }
            }
            Rectangle {
                visible: root.badge !== ""
                x: 8
                y: 8
                width: badgeText.implicitWidth + 14
                height: 22
                radius: 11
                color: "#d0101216"
                Text {
                    id: badgeText
                    anchors.centerIn: parent
                    text: root.badge
                    color: Theme.text
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
            }
            Rectangle {
                visible: root.progress > 0
                x: 8
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 8
                width: parent.width - 16
                height: 4
                radius: 2
                color: "#a0101216"
                Rectangle {
                    width: parent.width * Math.min(1, root.progress)
                    height: parent.height
                    radius: 2
                    color: Theme.accent
                }
            }
        }
        Text {
            width: parent.width
            text: root.show.title ?? ""
            color: Theme.text
            font.pixelSize: 13
            elide: Text.ElideRight
            maximumLineCount: root.caption ? 1 : 2
            wrapMode: Text.Wrap
        }
        Text {
            visible: root.caption !== ""
            width: parent.width
            text: root.caption
            color: Theme.muted
            font.pixelSize: 12
            elide: Text.ElideRight
        }
    }
}
