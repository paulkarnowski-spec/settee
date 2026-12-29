import QtQuick

Rectangle {
    id: toast
    property string message
    function show(m) { message = m; opacity = 1; gone.interval = Math.max(2600, m.length * 65); gone.restart() }
    anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 60 * Theme.u }
    width: Math.min(1100 * Theme.u, label.implicitWidth + 80 * Theme.u)
    height: label.height + 44 * Theme.u
    radius: 18 * Theme.u
    color: Theme.text
    opacity: 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 160 } }
    Text {
        id: label
        anchors.centerIn: parent
        width: Math.min(implicitWidth, 1020 * Theme.u)
        text: toast.message
        color: Theme.ground
        font.pixelSize: 27 * Theme.u
        font.weight: Font.Medium
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
    }
    Timer { id: gone; onTriggered: toast.opacity = 0 }
}
