import QtQuick
import QtQuick.Controls

GridView {
    id: root
    signal opened(var show)
    readonly property int columns: Math.max(1, Math.floor((width - Theme.side - 12) / 166))
    leftMargin: Theme.side
    topMargin: 12
    bottomMargin: 28
    cellWidth: Math.floor((width - Theme.side - 16) / columns)
    cellHeight: 288
    clip: true
    reuseItems: true
    keyNavigationEnabled: true
    boundsBehavior: Flickable.StopAtBounds
    model: Backend.results
    onModelChanged: currentIndex = 0
    ScrollBar.vertical: ScrollBar {}
    Keys.onReturnPressed: openCurrent()
    Keys.onEnterPressed: openCurrent()

    function openCurrent() {
        if (currentIndex >= 0 && currentIndex < count)
            opened(Backend.results[currentIndex])
    }

    delegate: Poster {
        required property var modelData
        required property int index
        show: modelData
        highlighted: root.activeFocus && GridView.isCurrentItem
        caption: [modelData.year || "", modelData.format, modelData.count ? modelData.count + " ep" : ""].filter(x => x).join(" · ")
        badge: Backend.dub && modelData.dub === 0 ? "No dub" : ""
        onClicked: root.opened(modelData)
    }
    BusyIndicator { anchors.centerIn: parent; running: Backend.searching && root.count === 0 }
    Text {
        anchors.centerIn: parent
        visible: !Backend.searching && root.count === 0 && Backend.error === ""
        text: "Nothing found. Try another spelling."
        color: Theme.muted
        font.pixelSize: 15
    }
}
