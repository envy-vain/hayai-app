import QtQuick
import QtQuick.Controls

Button {
    id: root
    property bool primary: false
    implicitHeight: Theme.control
    leftPadding: 18
    rightPadding: 18
    font.pixelSize: 14
    font.weight: primary ? Font.DemiBold : Font.Normal
    HoverHandler { cursorShape: Qt.PointingHandCursor }
    contentItem: Text {
        text: root.text
        font: root.font
        color: root.primary ? Theme.ink : Theme.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: height / 2
        color: root.primary ? Theme.accent : Theme.raised
        opacity: root.down ? 0.75 : root.hovered ? 0.9 : 1
        border.width: root.visualFocus ? 2 : 0
        border.color: Theme.text
    }
}
