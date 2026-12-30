import QtQuick
import QtQuick.Controls

// Pick a range of episodes of the open show: one arc, or all of them.
Popup {
    id: root
    width: 300
    padding: 18
    background: Rectangle { radius: Theme.radius; color: Theme.raised }

    readonly property var numbers: Backend.episodes.filter(e => e.available).map(e => e.number)
    readonly property int chosen: numbers.filter(n => n >= Number(from.text) && n <= Number(to.text)).length
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
    onOpened: from.forceActiveFocus()
    onAboutToShow: {
        from.text = Backend.resumeEpisode
        to.text = numbers.length ? numbers[numbers.length - 1] : ""
    }
    function start(first, last) {
        Backend.download(first, last)
        close()
    }

    component NumberField: TextField {
        width: 92
        height: 36
        horizontalAlignment: TextInput.AlignHCenter
        color: Theme.text
        font.pixelSize: 14
        selectByMouse: true
        inputMethodHints: Qt.ImhFormattedNumbersOnly
        validator: DoubleValidator { bottom: 0; decimals: 1; notation: DoubleValidator.StandardNotation }
        background: Rectangle { radius: 8; color: Theme.surface; border.width: parent.activeFocus ? 1 : 0; border.color: Theme.accent }
        onAccepted: if (root.chosen > 0) root.start(Number(from.text), Number(to.text))
    }
    contentItem: Column {
        spacing: 14
        Text {
            text: (Backend.dub ? "Dub" : "Sub") + " in " + Backend.quality + "p. Change it at the top."
            color: Theme.muted
            font.pixelSize: 12
        }
        Row {
            spacing: 10
            NumberField { id: from }
            Text { text: "to"; color: Theme.muted; font.pixelSize: 14; height: 36; verticalAlignment: Text.AlignVCenter }
            NumberField { id: to }
        }
        PillButton {
            width: parent.width
            primary: true
            enabled: root.chosen > 0
            opacity: enabled ? 1 : 0.4
            text: root.chosen === 1 ? "Download 1 episode" : "Download " + root.chosen + " episodes"
            onClicked: root.start(Number(from.text), Number(to.text))
        }
        PillButton {
            width: parent.width
            enabled: root.numbers.length > 0
            opacity: enabled ? 1 : 0.4
            text: "All " + root.numbers.length + " episodes"
            onClicked: root.start(root.numbers[0], root.numbers[root.numbers.length - 1])
        }
    }
}
