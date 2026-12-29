import QtQuick

// A focusable list of PanelRows. Skips headers, and keeps its place when the
// rows are rebuilt because something changed.
ListView {
    id: list
    property var rows: []
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    highlightMoveDuration: 140
    preferredHighlightBegin: 80 * Theme.u
    preferredHighlightEnd: height - 80 * Theme.u
    highlightRangeMode: ListView.ApplyRange
    keyNavigationEnabled: false

    onRowsChanged: {
        const keep = currentIndex
        model = rows
        currentIndex = Math.max(0, Math.min(keep, rows.length - 1))
        if (rows.length && rows[currentIndex].header) step(1)
    }
    function reset() {
        const on = rows.findIndex(r => r.on === true)
        currentIndex = on >= 0 ? on : 0
        if (rows.length && rows[currentIndex].header) step(1)
    }
    function step(d) {
        let i = currentIndex + d
        while (i >= 0 && i < rows.length && rows[i].header) i += d
        if (i < 0) { positionViewAtBeginning(); return false }
        if (i >= rows.length) return false
        currentIndex = i
        return true
    }
    function focusRow(item) { currentIndex = indexAtItem(item); forceActiveFocus() }
    function indexAtItem(item) { return item.index }

    delegate: PanelRow {
        required property var modelData
        required property int index
        width: list.width
        row: modelData
        current: ListView.isCurrentItem && list.activeFocus
        onPicked: { list.currentIndex = index; if (row.run) row.run() }
    }
    Keys.onPressed: e => {
        const r = rows[currentIndex] || {}
        if (e.key === Qt.Key_Down) { step(1); e.accepted = true }
        else if (e.key === Qt.Key_Up) { e.accepted = step(-1) }
        else if (e.key === Qt.Key_Left && r.less) { r.less(); e.accepted = true }
        else if (e.key === Qt.Key_Right && r.more) { r.more(); e.accepted = true }
        else if (Theme.isSelect(e.key)) { if (!e.isAutoRepeat && r.run) r.run(); e.accepted = true }
    }
}
