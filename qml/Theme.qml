pragma Singleton
import QtQuick

QtObject {
    readonly property color background: "#101216"
    readonly property color surface: "#191c22"
    readonly property color raised: "#23272f"
    readonly property color text: "#e7e9ee"
    readonly property color muted: "#8f96a3"
    readonly property color accent: "#8fb0f2"
    readonly property color ink: "#10151f"
    readonly property int radius: 10

    // Phones: bigger touch targets and less margin; the desktop layout is unchanged.
    readonly property bool mobile: Qt.platform.os === "android"
    readonly property int control: mobile ? 44 : 38
    property int side: 28 // page margin, set by Main for the window width
}
