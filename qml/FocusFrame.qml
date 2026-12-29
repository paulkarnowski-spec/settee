import QtQuick

// The outline that shows where you are. Drawn outside the item it surrounds.
Rectangle {
    property bool shown: false
    property real gap: 5 * Theme.u
    anchors.fill: parent
    anchors.margins: -gap
    color: "transparent"
    radius: 16 * Theme.u
    border.width: Math.max(2, 4 * Theme.u)
    border.color: Theme.text
    opacity: shown ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Theme.quick } }
}
