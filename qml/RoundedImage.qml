import QtQuick

Item {
    id: item
    property alias source: img.source
    property real radius: 12 * Theme.u
    // The thumbnailer answers with a single pixel when there is no picture.
    readonly property bool hasPicture: img.status === Image.Ready && img.implicitWidth > 1

    Image {
        id: img
        anchors.fill: parent
        asynchronous: true
        visible: false
        smooth: true
        mipmap: false
        fillMode: Image.Stretch
        sourceSize: String(source).startsWith("http") ? Qt.size(640, 0) : undefined
    }
    ShaderEffect {
        anchors.fill: parent
        property var source: img
        property real radius: item.radius
        property size size: Qt.size(width, height)
        property size imageSize: Qt.size(Math.max(1, img.implicitWidth), Math.max(1, img.implicitHeight))
        fragmentShader: "qrc:/shaders/rounded.frag.qsb"
        opacity: item.hasPicture ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 220 } }
    }
}
