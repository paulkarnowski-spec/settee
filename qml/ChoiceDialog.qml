import QtQuick

// A short list of things to do, in the middle of the screen.
FocusScope {
    id: dialog
    property string title
    property string text
    property var options: []
    property bool open: false
    property Item returnTo
    visible: open
    anchors.fill: parent

    function ask(title_, text_, options_) {
        title = title_; text = text_; options = options_
        if (!open) returnTo = root.activeFocusItem
        list.currentIndex = 0
        open = true
        list.forceActiveFocus()
    }
    function close() { open = false; if (returnTo) returnTo.forceActiveFocus(); returnTo = null }

    Rectangle { anchors.fill: parent; color: "#c0080b0e" }
    MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: dialog.close(); onWheel: {} }
    Rectangle {
        anchors.centerIn: parent
        width: 760 * Theme.u
        height: body.height + 84 * Theme.u
        radius: 22 * Theme.u
        color: Theme.raised
        Column {
            id: body
            y: 42 * Theme.u
            anchors { left: parent.left; right: parent.right; margins: 40 * Theme.u }
            spacing: 14 * Theme.u
            Text {
                width: parent.width
                text: dialog.title
                color: Theme.text
                font.pixelSize: 36 * Theme.u
                font.weight: Font.Bold
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                visible: text
                text: dialog.text
                color: Theme.dim
                font.pixelSize: 26 * Theme.u
                wrapMode: Text.Wrap
            }
            ListView {
                id: list
                width: parent.width
                height: contentHeight
                interactive: false
                keyNavigationEnabled: true // otherwise off when not interactive
                model: dialog.options
                delegate: Rectangle {
                    id: opt
                    required property var modelData
                    required property int index
                    readonly property bool hot: ListView.isCurrentItem && (app.inputMode !== "mouse" || area.containsMouse)
                    width: ListView.view.width
                    height: 76 * Theme.u
                    radius: 12 * Theme.u
                    color: hot ? Theme.text : "transparent"
                    Icon { id: oi; x: 20 * Theme.u; width: 36 * Theme.u; anchors.verticalCenter: parent.verticalCenter; name: opt.modelData.icon || ""; color: opt.hot ? Theme.ground : Theme.dim }
                    Text {
                        anchors { left: oi.right; leftMargin: 20 * Theme.u; right: parent.right; rightMargin: 16 * Theme.u; verticalCenter: parent.verticalCenter }
                        text: opt.modelData.label
                        color: opt.hot ? Theme.ground : Theme.text
                        font.pixelSize: 28 * Theme.u
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                    }
                    MouseArea {
                        id: area
                        anchors.fill: parent
                        hoverEnabled: true
                        onPositionChanged: if (app.pointing()) list.currentIndex = opt.index
                        onClicked: { list.currentIndex = opt.index; list.pick() }
                    }
                }
                function pick() {
                    const o = dialog.options[currentIndex]
                    dialog.close()
                    o.run()
                }
                Keys.onPressed: e => {
                    e.accepted = true
                    if (Theme.isSelect(e.key)) { if (!e.isAutoRepeat) pick() }
                    else if (Theme.isBack(e.key) || Theme.isMenu(e.key)) dialog.close()
                    else if (e.key === Qt.Key_Left || e.key === Qt.Key_Right) {}
                    else e.accepted = false
                }
            }
        }
    }
}
