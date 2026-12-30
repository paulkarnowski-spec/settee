pragma Singleton
import QtQuick

QtObject {
    // One unit is a pixel on a 1080p screen. Everything is sized in units, so
    // the interface looks the same from the sofa on any resolution.
    property real u: 1

    readonly property color ground: "#10151a"
    readonly property color raised: "#1b232a"
    readonly property color raisedHigh: "#27323b"
    readonly property color text: "#f3efe6"
    readonly property color dim: "#9aa5ab"
    readonly property color lamp: "#ffb454"     // progress and "on" states only
    readonly property color warn: "#ff8a70"

    readonly property real margin: 96 * u       // inside every TV's overscan area
    readonly property int quick: 130

    function time(s) {
        if (!(s >= 0)) return "0:00"
        s = Math.floor(s)
        const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60, sec = String(s % 60).padStart(2, "0")
        return h ? h + ":" + String(m).padStart(2, "0") + ":" + sec : m + ":" + sec
    }

    function isSelect(k) { return k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select }
    function isBack(k) { return k === Qt.Key_Escape || k === Qt.Key_Back || k === Qt.Key_Backspace }
    function isMenu(k) { return k === Qt.Key_Menu || k === Qt.Key_F10 }

    readonly property var icons: ({
        "play": "\ue13c", "pause": "\ue12e", "skip-back": "\ue15f", "skip-forward": "\ue160",
        "rewind": "\ue147", "fast-forward": "\ue0bd", "folder": "\ue0d7", "film": "\ue0d0",
        "music": "\ue122", "image": "\ue0f6", "hard-drive": "\ue0ed", "network": "\ue125",
        "server": "\ue153", "settings": "\ue154", "captions": "\ue3a4", "audio": "\ue55a",
        "volume": "\ue1ab", "muted": "\ue1ac", "queue": "\ue2e2", "x": "\ue1b2", "back": "\ue048",
        "house": "\ue0f5", "monitor": "\ue11d", "moon": "\ue11e", "download": "\ue0b2", "plus": "\ue13d", "link": "\ue102",
        "check": "\ue06c", "right": "\ue06f", "left": "\ue06e", "delete": "\ue0ae", "shift": "\ue1e4",
        "space": "\ue3dd", "maximize": "\ue112", "power": "\ue140", "clock": "\ue087",
        "folder-plus": "\ue0d9", "trash": "\ue18e", "grid": "\ue0ff", "list": "\ue106",
        "sliders": "\ue29a", "tv": "\ue195", "warning": "\ue193", "loader": "\ue10a", "usb": "\ue356",
        "refresh": "\ue145", "gamepad": "\ue0df", "enter": "\ue0a1", "star": "\ue176"
    })
}
