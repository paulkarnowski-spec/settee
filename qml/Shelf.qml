import QtQuick

// A titled, horizontally scrolling row on the home screen.
Column {
    id: shelf
    property string title
    property alias model: list.model
    property alias list: list
    property real itemWidth
    property real itemHeight
    property Component card
    signal activated(var entry)
    signal menuRequested(var entry)
    signal entered
    signal emptied // while it had focus

    spacing: 22 * Theme.u
    visible: list.count > 0

    Text {
        x: Theme.margin
        text: shelf.title
        color: Theme.text
        font.pixelSize: 32 * Theme.u
        font.weight: Font.Bold
    }
    ListView {
        id: list
        width: shelf.width
        height: shelf.itemHeight + 16 * Theme.u // room for the focus outline
        orientation: ListView.Horizontal
        spacing: 28 * Theme.u
        leftMargin: Theme.margin
        rightMargin: Theme.margin
        preferredHighlightBegin: Theme.margin
        preferredHighlightEnd: width - Theme.margin
        highlightRangeMode: app.inputMode === "mouse" ? ListView.NoHighlightRange : ListView.ApplyRange
        highlightMoveDuration: 220
        highlightFollowsCurrentItem: app.inputMode !== "mouse" // it has a wheel for that
        cacheBuffer: 2000
        delegate: Item {
            id: cell
            required property var modelData
            required property int index
            readonly property bool current: ListView.isCurrentItem && list.activeFocus && (app.inputMode !== "mouse" || area.containsMouse)
            width: shelf.itemWidth
            height: shelf.itemHeight
            Loader {
                anchors.fill: parent
                sourceComponent: shelf.card
                property var entry: cell.modelData
                property bool current: cell.current
            }
            MouseArea {
                id: area
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onPositionChanged: if (app.pointing()) { list.currentIndex = cell.index; list.forceActiveFocus() }
                onClicked: m => m.button === Qt.RightButton ? shelf.menuRequested(cell.modelData) : shelf.activated(cell.modelData)
            }
        }
        onCountChanged: if (!count && focus) shelf.emptied()
        onActiveFocusChanged: if (activeFocus) shelf.entered()
        Keys.onPressed: e => {
            const entry = list.model[list.currentIndex]
            if (!entry) return
            if (Theme.isSelect(e.key) && !e.isAutoRepeat) { shelf.activated(entry); e.accepted = true }
            else if (Theme.isMenu(e.key)) { shelf.menuRequested(entry); e.accepted = true }
        }
    }
}
