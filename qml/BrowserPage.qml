import QtQuick

FocusScope {
    id: page
    property string title
    property string forcedView // "", "grid" or "list"
    property int restoreRow: 0
    signal back
    signal openFolder(string uri, string title)
    signal playRow(int row)

    readonly property bool listView: forcedView ? forcedView === "list" : files.mostlyAudio
    readonly property alias currentRow: grid.currentIndex
    readonly property var kindIcons: ["folder", "film", "music", "image", "queue", "film"]

    function menu() {
        const e = files.entry(grid.currentIndex)
        const o = []
        if (e.kind && files.count) {
            if (files.data(files.index(grid.currentIndex, 0), 262) > 0)
                o.push({ label: qsTr("Start from the beginning"), icon: "skip-back", run: () => {
                    const q = files.queueFrom(grid.currentIndex); core.play(q.items, q.index, false) } },
                    { label: qsTr("Mark as not watched"), icon: "x", run: () => history.forget(e.id) })
        }
        // Where it is, for telling two "Season 1"s apart.
        const above = root.trail.map(t => t.title)
        const folderIcon = files.uri.startsWith("dlna://") ? "tv" : "folder"
        if (e.kind === 0)
            o.push(root.favouriteOption({ uri: e.id, title: e.title, detail: above.join(" › "), icon: folderIcon }, "“" + e.title + "”"))
        o.push(root.favouriteOption({ uri: files.uri, title: page.title, detail: above.slice(0, -1).join(" › "), icon: folderIcon }, qsTr("this folder")))
        for (const [k, label] of [["name", qsTr("Sort by name")], ["newest", qsTr("Sort by newest")], ["largest", qsTr("Sort by largest")]])
            o.push({ label: label, icon: files.sort === k ? "check" : "", run: () => { files.sort = k; app.setSetting("sort", k) } })
        o.push(listView ? { label: qsTr("Show as pictures"), icon: "grid", run: () => page.forcedView = "grid" }
                        : { label: qsTr("Show as a list"), icon: "list", run: () => page.forcedView = "list" })
        o.push({ label: qsTr("Refresh"), icon: "refresh", run: () => files.open(files.uri) })
        root.choose(page.title, "", o)
    }

    Item {
        id: head
        width: parent.width
        height: 160 * Theme.u
        PillButton {
            id: backButton
            x: Theme.margin
            anchors.verticalCenter: parent.verticalCenter
            icon: "back"
            onClicked: page.back()
            Keys.onDownPressed: grid.forceActiveFocus()
        }
        Text {
            anchors { left: backButton.right; leftMargin: 30 * Theme.u; right: tally.left; rightMargin: 30 * Theme.u
                      verticalCenter: parent.verticalCenter }
            text: page.title
            color: Theme.text
            font.pixelSize: 44 * Theme.u
            font.weight: Font.Bold
            elide: Text.ElideRight
        }
        Text {
            id: tally
            anchors { right: parent.right; rightMargin: Theme.margin; verticalCenter: parent.verticalCenter }
            text: files.count ? (grid.currentIndex + 1) + " / " + files.count : ""
            color: Theme.dim
            font.pixelSize: 26 * Theme.u
        }
    }

    GridView {
        id: grid
        focus: true
        clip: true
        anchors { top: head.bottom; bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
        width: parent.width - 2 * Theme.margin + gutter
        readonly property real gutter: 32 * Theme.u
        readonly property int columns: page.listView ? 1 : Math.max(2, Math.round(width / (440 * Theme.u)))
        topMargin: 14 * Theme.u
        bottomMargin: 120 * Theme.u
        cellWidth: Math.floor(width / columns)
        cellHeight: page.listView ? 96 * Theme.u : (cellWidth - gutter) * 9 / 16 + 116 * Theme.u
        model: files
        highlightMoveDuration: 200
        preferredHighlightBegin: 20 * Theme.u
        preferredHighlightEnd: height - 120 * Theme.u
        highlightRangeMode: app.inputMode === "mouse" ? GridView.NoHighlightRange : GridView.ApplyRange
        highlightFollowsCurrentItem: app.inputMode !== "mouse" // it has a wheel for that
        keyNavigationWraps: false
        cacheBuffer: 800
        onCountChanged: {
            if (page.restoreRow > 0 && count > page.restoreRow) {
                currentIndex = page.restoreRow
                page.restoreRow = 0
                positionViewAtIndex(currentIndex, GridView.Center)
            } else if (currentIndex < 0 && count > 0) currentIndex = 0
        }
        add: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 160 } }

        delegate: Item {
            id: cell
            required property int index
            required property int kind
            required property string title
            required property string thumb
            required property string detail
            required property real progress
            readonly property bool current: GridView.isCurrentItem && grid.activeFocus && (app.inputMode !== "mouse" || area.containsMouse)
            width: grid.cellWidth
            height: grid.cellHeight

            Loader {
                x: grid.gutter / 2
                width: parent.width - grid.gutter
                sourceComponent: page.listView ? rowCard : pictureCard
            }
            Component {
                id: pictureCard
                MediaCard {
                    title: cell.title
                    thumb: cell.thumb
                    progress: cell.progress
                    fallbackIcon: page.kindIcons[cell.kind]
                    current: cell.current
                }
            }
            Component {
                id: rowCard
                Rectangle {
                    height: 84 * Theme.u
                    radius: 12 * Theme.u
                    color: cell.current ? Theme.raisedHigh : "transparent"
                    Icon {
                        id: rowIcon
                        x: 24 * Theme.u
                        anchors.verticalCenter: parent.verticalCenter
                        name: page.kindIcons[cell.kind]
                        color: Theme.dim
                    }
                    Text {
                        anchors { left: rowIcon.right; leftMargin: 26 * Theme.u; right: rowDetail.left; rightMargin: 26 * Theme.u
                                  verticalCenter: parent.verticalCenter }
                        text: cell.title
                        color: Theme.text
                        font.pixelSize: 28 * Theme.u
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                    }
                    Text {
                        id: rowDetail
                        anchors { right: parent.right; rightMargin: 26 * Theme.u; verticalCenter: parent.verticalCenter }
                        text: cell.progress >= 1 && cell.kind === 1 ? qsTr("Watched") : cell.detail
                        color: Theme.dim
                        font.pixelSize: 23 * Theme.u
                    }
                    FocusFrame { shown: cell.current; gap: 0; radius: parent.radius }
                }
            }
            MouseArea {
                id: area
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onPositionChanged: if (app.pointing()) { grid.currentIndex = cell.index; grid.forceActiveFocus() }
                onClicked: m => {
                    grid.currentIndex = cell.index
                    m.button === Qt.RightButton ? page.menu() : grid.activate()
                }
            }
        }

        function activate() {
            const e = files.entry(currentIndex)
            if (e.kind === undefined) return
            if (e.kind === 0) page.openFolder(e.id, e.title)
            else page.playRow(currentIndex)
        }
        function page_(dir) {
            const step = columns * Math.max(1, Math.floor(height / cellHeight))
            currentIndex = Math.max(0, Math.min(count - 1, currentIndex + dir * step))
        }
        Keys.onUpPressed: e => {
            if (currentIndex < columns) { if (!e.isAutoRepeat) backButton.forceActiveFocus() }
            else moveCurrentIndexUp()
        }
        Keys.onPressed: e => {
            e.accepted = true
            if (Theme.isSelect(e.key)) { if (!e.isAutoRepeat) activate() }
            else if (Theme.isMenu(e.key)) page.menu()
            else if (e.key === Qt.Key_PageUp || e.key === Qt.Key_MediaPrevious) page_(-1)
            else if (e.key === Qt.Key_PageDown || e.key === Qt.Key_MediaNext) page_(1)
            else if (e.key === Qt.Key_Home) currentIndex = 0
            else if (e.key === Qt.Key_End) currentIndex = count - 1
            else e.accepted = false
        }
    }

    Column { // loading, empty and error states
        anchors.centerIn: parent
        width: 900 * Theme.u
        spacing: 24 * Theme.u
        visible: !files.count
        Icon {
            id: stateIcon
            anchors.horizontalCenter: parent.horizontalCenter
            name: files.loading ? "loader" : files.error ? "warning" : "folder"
            size: 72 * Theme.u
            color: Theme.dim
            RotationAnimation on rotation { running: files.loading && page.visible; from: 0; to: 360; duration: 1100; loops: Animation.Infinite; onStopped: stateIcon.rotation = 0 }
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: files.loading ? qsTr("Opening…") : files.error || qsTr("Nothing playable in this folder.")
            color: Theme.dim
            font.pixelSize: 30 * Theme.u
        }
    }
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 110 * Theme.u
        gradient: Gradient {
            GradientStop { position: 0; color: "#0010151a" }
            GradientStop { position: 0.45; color: Theme.ground }
        }
    }
    HintBar {
        anchors { right: parent.right; rightMargin: Theme.margin; bottom: parent.bottom; bottomMargin: 34 * Theme.u }
        hints: [{ button: "select", label: qsTr("Open") }, { button: "page", label: qsTr("Page") },
                { button: "menu", label: qsTr("Options") }, { button: "back", label: qsTr("Back") }]
    }
    Keys.onPressed: e => { if (Theme.isBack(e.key)) { page.back(); e.accepted = true } }
}
