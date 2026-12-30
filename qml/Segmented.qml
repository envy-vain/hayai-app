import QtQuick

// Row of mutually exclusive choices.
Rectangle {
    id: root
    property var options: [] // [{ label, value }]
    property var value
    signal picked(var value)

    implicitWidth: row.width + 6
    implicitHeight: Theme.control - 2
    radius: height / 2
    color: Theme.surface

    Row {
        id: row
        x: 3
        y: 3
        Repeater {
            model: root.options
            Rectangle {
                id: option
                required property var modelData
                readonly property bool current: modelData.value === root.value
                width: label.implicitWidth + (Theme.mobile ? 18 : 24)
                height: root.height - 6
                radius: height / 2
                color: current ? Theme.accent : hover.hovered ? Theme.raised : "transparent"
                Text {
                    id: label
                    anchors.centerIn: parent
                    text: option.modelData.label
                    font.pixelSize: 13
                    font.weight: option.current ? Font.DemiBold : Font.Normal
                    color: option.current ? Theme.ink : Theme.muted
                }
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.picked(option.modelData.value) }
            }
        }
    }
}
