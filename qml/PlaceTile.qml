import QtQuick

Rectangle {
    id: tile
    property string icon
    property string title
    property string detail
    property bool current: false
    radius: 12 * Theme.u
    color: current ? Theme.raisedHigh : Theme.raised
    scale: current ? 1.035 : 1
    Behavior on scale { NumberAnimation { duration: Theme.quick; easing.type: Easing.OutCubic } }

    Icon {
        id: glyph
        x: 26 * Theme.u
        anchors.verticalCenter: parent.verticalCenter
        name: tile.icon
        size: 46 * Theme.u
        color: tile.current ? Theme.text : Theme.dim
    }
    Column {
        anchors { left: glyph.right; leftMargin: 24 * Theme.u; right: parent.right; rightMargin: 18 * Theme.u
                  verticalCenter: parent.verticalCenter }
        Text {
            width: parent.width
            text: tile.title
            color: Theme.text
            font.pixelSize: 27 * Theme.u
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            visible: tile.detail
            text: tile.detail
            color: Theme.dim
            font.pixelSize: 21 * Theme.u
            elide: Text.ElideMiddle
        }
    }
    FocusFrame { shown: tile.current }
}
