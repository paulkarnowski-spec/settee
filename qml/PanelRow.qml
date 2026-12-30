import QtQuick

// One line of a menu. `row` is one of:
//   { header }                          a section title
//   { label, detail, on, run }          something to pick; `on` draws the tick
//   { label, value, less, more, run }   a value changed with left and right
//   { label, value, opens, run }        leads to another list
//   { label, detail, full }             something to read; the detail wraps
Rectangle {
    id: item
    property var row: ({})
    property bool chosen: false // where the keys or pad are
    readonly property bool current: chosen && (app.inputMode !== "mouse" || area.containsMouse)
    signal picked
    readonly property bool stepper: !!row.less

    implicitHeight: row.full ? words.height + 30 * Theme.u : (row.header ? 76 : row.detail ? 98 : 74) * Theme.u
    radius: 12 * Theme.u
    color: current && !row.header ? Theme.text : "transparent"
    readonly property color ink: current ? Theme.ground : Theme.text
    readonly property color softInk: current ? "#47525a" : Theme.dim

    Text {
        visible: !!item.row.header
        anchors { left: parent.left; leftMargin: 22 * Theme.u; bottom: parent.bottom; bottomMargin: 12 * Theme.u }
        text: item.row.header || ""
        color: Theme.dim
        font.pixelSize: 23 * Theme.u
        font.weight: Font.DemiBold
    }
    Column {
        id: words
        visible: !item.row.header
        anchors { left: parent.left; leftMargin: 22 * Theme.u; right: side.left; rightMargin: 16 * Theme.u
                  verticalCenter: parent.verticalCenter }
        Text {
            width: parent.width
            text: item.row.label || ""
            color: item.ink
            font.pixelSize: 27 * Theme.u
            font.weight: Font.Medium
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            visible: !!item.row.detail
            text: item.row.detail || ""
            color: item.softInk
            font.pixelSize: (item.row.full ? 24 : 21) * Theme.u
            elide: item.row.full ? Text.ElideNone : Text.ElideRight
            wrapMode: item.row.full ? Text.Wrap : Text.NoWrap
        }
    }
    Row {
        id: side
        anchors { right: parent.right; rightMargin: 20 * Theme.u; verticalCenter: parent.verticalCenter }
        spacing: 10 * Theme.u
        z: 1
        Icon {
            visible: item.stepper; name: "left"; color: item.softInk; anchors.verticalCenter: parent.verticalCenter
            MouseArea { anchors.fill: parent; anchors.margins: -10 * Theme.u; onClicked: item.row.less() }
        }
        Text {
            visible: item.row.value !== undefined
            text: item.row.value !== undefined ? item.row.value : ""
            color: item.ink
            font.pixelSize: 25 * Theme.u
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            width: item.stepper ? Math.max(implicitWidth, 120 * Theme.u) : implicitWidth
            anchors.verticalCenter: parent.verticalCenter
        }
        Icon {
            visible: item.stepper; name: "right"; color: item.softInk; anchors.verticalCenter: parent.verticalCenter
            MouseArea { anchors.fill: parent; anchors.margins: -10 * Theme.u; onClicked: item.row.more() }
        }
        Icon {
            visible: !!item.row.opens
            name: "right"
            color: item.softInk
            anchors.verticalCenter: parent.verticalCenter
        }
        Icon {
            visible: item.row.on === true
            name: "check"
            color: item.current ? Theme.ground : Theme.lamp
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        z: 0
        hoverEnabled: true
        enabled: !item.row.header
        onPositionChanged: if (app.pointing()) item.ListView.view.focusRow(item)
        onClicked: item.picked()
    }
}
