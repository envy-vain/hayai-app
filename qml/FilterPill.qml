import QtQuick
import QtQuick.Controls

// One filter: shows its choice and opens a list to change it.
PillButton {
    id: root
    property string name
    property var options: [] // [{ label, value }]; the first one means "any"
    property var value: ""
    readonly property bool opened: menu.opened
    signal picked(var value)
    function close() { menu.close() }

    primary: value !== options[0].value
    text: primary ? options.find(o => o.value === value).label : name
    leftPadding: 16
    rightPadding: 32
    focusPolicy: Qt.NoFocus
    onClicked: menu.opened ? menu.close() : menu.open()

    Text { // turned, because Android's font has no arrow pointing down like this
        x: root.width - 24
        anchors.verticalCenter: parent.verticalCenter
        rotation: 90
        text: "›"
        color: root.primary ? Theme.ink : Theme.muted
        font.pixelSize: 18
    }
    Popup {
        id: menu
        y: root.height + 6
        width: 190
        height: Math.min(list.contentHeight + 12, 380)
        margins: 8 // stays on the screen
        padding: 6
        closePolicy: Popup.CloseOnPressOutsideParent
        background: Rectangle { radius: Theme.radius; color: Theme.raised; border.color: Theme.surface }
        contentItem: ListView {
            id: list
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.options
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: option
                required property var modelData
                readonly property bool current: modelData.value === root.value
                width: list.width
                height: Theme.control
                radius: 7
                color: current ? Theme.accent : hover.hovered ? Theme.surface : "transparent"
                Text {
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: option.modelData.label
                    color: option.current ? Theme.ink : Theme.text
                    font.pixelSize: 14
                }
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler {
                    onTapped: {
                        menu.close()
                        root.picked(option.modelData.value)
                    }
                }
            }
        }
    }
}
