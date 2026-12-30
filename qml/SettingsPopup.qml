import QtQuick
import QtQuick.Controls

Popup {
    id: root
    width: 330
    padding: 18
    background: Rectangle { radius: Theme.radius; color: Theme.raised }

    component Option: Switch {
        id: option
        property string note
        width: parent.width
        contentItem: Column {
            leftPadding: 0
            rightPadding: option.indicator.width + 12
            Text { text: option.text; color: Theme.text; font.pixelSize: 14 }
            Text {
                width: option.width - option.indicator.width - 12
                text: option.note
                color: Theme.muted
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }
        indicator: Rectangle {
            x: option.width - width
            y: (option.height - height) / 2
            width: 40
            height: 22
            radius: 11
            color: option.checked ? Theme.accent : Theme.surface
            Rectangle {
                x: option.checked ? 20 : 2
                y: 2
                width: 18
                height: 18
                radius: 9
                color: option.checked ? Theme.ink : Theme.muted
                Behavior on x { NumberAnimation { duration: 100 } }
            }
        }
    }
    contentItem: Column {
        spacing: 10
        Option { text: "Skip intros"; note: "Rewind to watch one anyway"; checked: Backend.skipIntros; onToggled: Backend.skipIntros = checked }
        Option { text: "Play next episode"; checked: Backend.autoNext; onToggled: Backend.autoNext = checked }
        Option { text: "Hide spoilers"; note: "No titles or pictures for episodes you haven't seen"; checked: Backend.hideSpoilers; onToggled: Backend.hideSpoilers = checked }
        Option { text: "Load the whole episode"; note: "Survives bad WiFi. Turn off to only load 90 seconds ahead and waste nothing if you stop early."; checked: Backend.preload; onToggled: Backend.preload = checked }
        Text { x: 6; text: "Version " + Qt.application.version; color: Theme.muted; font.pixelSize: 12 }
    }
}
