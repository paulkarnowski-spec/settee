import QtQuick

Text {
    property string name
    property real size: 32 * Theme.u
    text: Theme.icons[name] || ""
    font.family: "lucide"
    font.pixelSize: Math.max(1, size)
    color: Theme.text
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
}
