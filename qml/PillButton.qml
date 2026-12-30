import QtQuick

Rectangle {
    id: b
    property string icon
    property string label
    property bool big: false
    signal clicked
    readonly property bool hot: activeFocus && (app.inputMode !== "mouse" || area.containsMouse)

    implicitHeight: (big ? 88 : 68) * Theme.u
    implicitWidth: label ? row.implicitWidth + 52 * Theme.u : implicitHeight
    radius: height / 2
    color: hot ? Theme.text : Theme.raisedHigh
    activeFocusOnTab: true
    Behavior on color { ColorAnimation { duration: Theme.quick } }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 14 * Theme.u
        Icon {
            visible: b.icon
            name: b.icon
            size: (b.big ? 40 : 30) * Theme.u
            color: b.hot ? Theme.ground : Theme.text
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            visible: b.label
            text: b.label
            font.pixelSize: 26 * Theme.u
            font.weight: Font.DemiBold
            color: b.hot ? Theme.ground : Theme.text
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    Keys.onPressed: e => {
        if (Theme.isSelect(e.key) && !e.isAutoRepeat) { b.clicked(); e.accepted = true }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        onPositionChanged: if (app.pointing()) b.forceActiveFocus()
        onClicked: { b.forceActiveFocus(); b.clicked() }
    }
}
