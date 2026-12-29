import QtQuick

// A 16:9 picture with a title under it.
Item {
    id: card
    property string title
    property string detail
    property string thumb
    property string fallbackIcon: "film"
    property real progress: 0
    property bool current: false
    readonly property real artHeight: width * 9 / 16
    implicitHeight: artHeight + 92 * Theme.u

    Item {
        id: art
        width: parent.width
        height: card.artHeight
        scale: card.current ? 1.035 : 1
        Behavior on scale { NumberAnimation { duration: Theme.quick; easing.type: Easing.OutCubic } }
        Rectangle {
            anchors.fill: parent
            radius: 12 * Theme.u
            color: card.current ? Theme.raisedHigh : Theme.raised
            Icon {
                anchors.centerIn: parent
                name: card.fallbackIcon
                size: 72 * Theme.u
                color: Theme.dim
                visible: !pic.hasPicture
            }
        }
        RoundedImage { id: pic; anchors.fill: parent; source: card.thumb }
        Rectangle { // watched
            visible: card.progress >= 1
            anchors { right: parent.right; top: parent.top; margins: 12 * Theme.u }
            width: 40 * Theme.u; height: width; radius: width / 2
            color: Theme.ground
            Icon { anchors.centerIn: parent; name: "check"; size: 24 * Theme.u; color: Theme.lamp }
        }
        Rectangle { // part watched
            visible: card.progress > 0 && card.progress < 1
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 14 * Theme.u }
            height: 7 * Theme.u; radius: height / 2
            color: "#b0000000"
            Rectangle {
                width: Math.max(parent.height, parent.width * card.progress)
                height: parent.height; radius: height / 2
                color: Theme.lamp
            }
        }
        FocusFrame { shown: card.current }
    }
    Text {
        anchors { top: art.bottom; topMargin: 18 * Theme.u; left: parent.left; right: parent.right }
        text: card.title
        color: card.current ? Theme.text : Theme.dim
        font.pixelSize: 25 * Theme.u
        font.weight: Font.Medium
        lineHeight: 1.05
        wrapMode: Text.Wrap
        maximumLineCount: 2
        elide: Text.ElideRight
    }
}
