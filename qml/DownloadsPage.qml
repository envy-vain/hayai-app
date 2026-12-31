import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ListView {
    id: root
    signal opened(var show)
    leftMargin: Theme.side
    onLeftMarginChanged: contentX = -leftMargin // a ListView doesn't move its content by itself
    topMargin: 12
    bottomMargin: 28
    spacing: 8
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    model: Backend.downloads
    ScrollBar.vertical: ScrollBar { onPressedChanged: if (!pressed) root.place = root.contentY - root.originY }

    // As on the show page: the list is replaced on every change, so put it back where it was.
    property real place: -topMargin
    onMovementEnded: place = contentY - originY
    onModelChanged: Qt.callLater(restore)
    onOriginYChanged: Qt.callLater(restore)
    function restore() {
        if (!moving)
            contentY = Math.max(originY - topMargin, Math.min(originY + place, originY + contentHeight + bottomMargin - height))
    }

    header: RowLayout {
        width: root.width - 2 * Theme.side
        height: 52
        Text {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            text: "Downloads"
            color: Theme.text
            font.pixelSize: 18
            font.weight: Font.DemiBold
        }
        PillButton {
            readonly property var unfinished: Backend.downloads.filter(d => d.state !== "done")
            Layout.alignment: Qt.AlignTop
            visible: unfinished.length > 1
            text: "Cancel all " + unfinished.length
            onClicked: unfinished.reverse().forEach(d => Backend.removeDownload(d.key)) // the running one last
        }
        PillButton { // Android keeps them in the app's own storage, which no file manager opens
            visible: !Theme.mobile
            Layout.alignment: Qt.AlignTop
            text: "Open folder"
            onClicked: Backend.openDownloadFolder()
        }
    }

    delegate: Rectangle {
        id: row
        required property var modelData
        readonly property bool active: modelData.state === "active"
        readonly property bool badSubs: modelData.state === "done" && !!modelData.subs // trying again keeps the video until the new one is there
        readonly property bool narrow: root.width < 600 // buttons under the text
        width: root.width - 2 * Theme.side
        height: narrow ? 72 + Theme.control + 8 : 72
        radius: Theme.radius
        color: Theme.surface

        GridLayout {
            anchors { fill: parent; leftMargin: 8; rightMargin: 16; topMargin: row.narrow ? 8 : 0; bottomMargin: row.narrow ? 8 : 0 }
            columns: row.narrow ? 2 : 3
            columnSpacing: 14
            rowSpacing: 4
            Image {
                Layout.rowSpan: row.narrow ? 2 : 1
                Layout.alignment: Qt.AlignTop
                Layout.topMargin: row.narrow ? 0 : 8
                Layout.preferredWidth: 40
                Layout.preferredHeight: 56
                source: row.modelData.show.cover
                sourceSize.width: 230
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                TapHandler { onTapped: root.opened(row.modelData.show) }
            }
            Column {
                Layout.fillWidth: true
                spacing: 5
                Text {
                    width: parent.width
                    text: row.modelData.show.title + "  ·  Episode " + row.modelData.episode
                    color: Theme.text
                    font.pixelSize: 14
                    elide: Text.ElideRight
                }
                Text {
                    width: parent.width
                    color: row.modelData.state === "failed" ? "#f0a8a8" : Theme.muted
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    text: [row.modelData.dub ? "Dub" : "Sub",
                           row.modelData.state === "done" ? Math.round(row.modelData.bytes / 1e6) + " MB" : row.modelData.quality + "p",
                           row.active ? Math.round(Backend.downloadPercent) + "%" : ({ queued: "Waiting", done: "Saved", failed: "Failed: " + row.modelData.error })[row.modelData.state],
                           row.badSubs ? (row.modelData.subs === "none" ? "No subtitles" : "Subtitles may be missing") : "",
                           row.active ? Backend.downloadSpeed : ""].filter(x => x).join("  ·  ")
                }
                Rectangle {
                    visible: row.active
                    width: parent.width
                    height: 4
                    radius: 2
                    color: Theme.raised
                    Rectangle { width: parent.width * Backend.downloadPercent / 100; height: 4; radius: 2; color: Theme.accent }
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                spacing: 14
                PillButton {
                    visible: row.modelData.state === "done"
                    primary: true
                    text: "Play"
                    onClicked: Backend.playDownload(row.modelData)
                }
                PillButton { visible: row.modelData.state === "failed" || row.badSubs; text: "Try again"; onClicked: Backend.retryDownload(row.modelData.key) }
                PillButton {
                    property bool sure: false
                    text: row.modelData.state !== "done" ? "Cancel" : sure ? "Really delete?" : "Delete"
                    onClicked: {
                        if (row.modelData.state === "done" && !sure)
                            sure = true
                        else
                            Backend.removeDownload(row.modelData.key)
                    }
                    Timer { running: parent.sure; interval: 3000; onTriggered: parent.sure = false }
                }
            }
        }
    }
    Text {
        anchors.centerIn: parent
        visible: root.count === 0
        text: "Nothing downloaded."
        color: Theme.muted
        font.pixelSize: 15
    }
}
