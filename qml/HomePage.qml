import QtQuick

FocusScope {
    id: home
    signal openPlace(string uri, string title)
    signal playRecent(var entry)
    signal settingsRequested

    readonly property var networkItems: {
        const l = []
        for (const s of dlna.servers)
            l.push({ title: s.title, detail: qsTr("Media server"), icon: "tv", uri: s.uri })
        for (const s of app.shares)
            l.push({ title: s.title, detail: s.detail, icon: "server", uri: s.uri, share: true })
        l.push({ title: qsTr("Add a network folder"), icon: "folder-plus", action: "share" })
        l.push({ title: qsTr("Open an address"), detail: qsTr("Stream or web video"), icon: "link", action: "url" })
        return l
    }

    function firstFocus() {
        (recent.visible ? recent : favourites.visible ? favourites : local.visible ? local : network).list.forceActiveFocus()
    }
    // The last item of a row was removed, and the row with it.
    function refocus() { Qt.callLater(() => { if (home.enabled && !core.active) firstFocus() }) }
    function reveal(shelf) {
        const top = shelf.y - 30 * Theme.u, bottom = shelf.y + shelf.height + 60 * Theme.u
        if (shelf === recent) flick.contentY = 0
        else if (top < flick.contentY) flick.contentY = Math.max(0, top)
        else if (bottom > flick.contentY + flick.height) flick.contentY = Math.min(top, bottom - flick.height)
    }

    Item {
        id: bar
        width: parent.width
        height: 150 * Theme.u
        z: 1
        Text {
            x: Theme.margin
            anchors.verticalCenter: parent.verticalCenter
            text: "Settee"
            color: Theme.text
            font.pixelSize: 46 * Theme.u
            font.weight: Font.Bold
            font.letterSpacing: -1 * Theme.u
        }
        Row {
            anchors { right: parent.right; rightMargin: Theme.margin; verticalCenter: parent.verticalCenter }
            spacing: 34 * Theme.u
            Text {
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.dim
                font.pixelSize: 32 * Theme.u
                font.weight: Font.Medium
                property date now: new Date()
                text: now.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
                Timer { interval: 5000; running: true; repeat: true; onTriggered: parent.now = new Date() }
            }
            PillButton {
                id: gear
                icon: "settings"
                onClicked: home.settingsRequested()
                Keys.onDownPressed: home.firstFocus()
                KeyNavigation.right: power
            }
            PillButton {
                id: power
                icon: "power"
                onClicked: root.askPower()
                Keys.onDownPressed: home.firstFocus()
            }
        }
    }

    Flickable {
        id: flick
        anchors { top: bar.bottom; left: parent.left; right: parent.right; bottom: parent.bottom }
        contentHeight: column.height + 130 * Theme.u
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Behavior on contentY { enabled: !flick.moving; NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

        Column {
            id: column
            width: parent.width
            topPadding: 10 * Theme.u
            spacing: 46 * Theme.u

            Shelf {
                id: recent
                width: parent.width
                title: qsTr("Continue watching")
                model: history.recent
                itemWidth: 440 * Theme.u
                itemHeight: itemWidth * 9 / 16 + 92 * Theme.u
                card: Component {
                    MediaCard {
                        title: entry.title
                        thumb: entry.thumb || ""
                        progress: entry.progress
                        current: parent.current
                    }
                }
                onActivated: e => home.playRecent(e)
                onMenuRequested: e => root.choose(e.title, "", [
                    { label: qsTr("Resume"), icon: "play", run: () => home.playRecent(e) },
                    { label: qsTr("Start from the beginning"), icon: "skip-back", run: () => core.play([e], 0, false) },
                    { label: qsTr("Remove from this list"), icon: "x", run: () => history.forget(e.id) }])
                onEntered: home.reveal(recent)
                onEmptied: home.refocus()
                list.KeyNavigation.up: gear
                list.KeyNavigation.down: favourites.list
            }
            Shelf {
                id: favourites
                width: parent.width
                title: qsTr("Favourites")
                model: app.favourites
                itemWidth: 400 * Theme.u
                itemHeight: 132 * Theme.u
                card: tileCard
                onActivated: e => home.openPlace(e.uri, e.title)
                onMenuRequested: e => root.choose(e.title, e.detail, [
                    { label: qsTr("Open"), icon: "folder", run: () => home.openPlace(e.uri, e.title) }, root.favouriteOption(e)])
                onEntered: home.reveal(favourites)
                onEmptied: home.refocus()
                list.KeyNavigation.up: recent.visible ? recent.list : gear
                list.KeyNavigation.down: local.list
            }
            Shelf {
                id: local
                width: parent.width
                title: qsTr("On this computer")
                model: app.places
                itemWidth: 340 * Theme.u
                itemHeight: 132 * Theme.u
                card: tileCard
                onActivated: e => home.openPlace(e.uri, e.title)
                onMenuRequested: e => root.choose(e.title, e.detail || "", [root.favouriteOption(e)])
                onEntered: home.reveal(local)
                list.KeyNavigation.up: favourites.visible ? favourites.list : recent.visible ? recent.list : gear
                list.KeyNavigation.down: network.list
            }
            Shelf {
                id: network
                width: parent.width
                title: qsTr("On your network")
                model: home.networkItems
                itemWidth: 400 * Theme.u
                itemHeight: 132 * Theme.u
                card: tileCard
                onActivated: e => {
                    if (e.action === "share") root.promptShare()
                    else if (e.action === "url") root.promptUrl()
                    else home.openPlace(e.uri, e.title)
                }
                onMenuRequested: e => {
                    if (e.share)
                        root.choose(e.title, e.detail, [root.favouriteOption(e),
                            { label: qsTr("Remove this network folder"), icon: "trash", run: () => app.removeShare(e.uri) }])
                    else root.choose(e.uri ? e.title : qsTr("On your network"), "", (e.uri ? [root.favouriteOption(e)] : []).concat([
                            { label: qsTr("Search for media servers again"), icon: "refresh", run: () => { dlna.search(); root.toast(qsTr("Searching…")) } }]))
                }
                onEntered: home.reveal(network)
                list.KeyNavigation.up: local.visible ? local.list : favourites.visible ? favourites.list : recent.visible ? recent.list : gear
            }
        }
        Component {
            id: tileCard
            PlaceTile {
                icon: entry.icon
                title: entry.title
                detail: entry.detail || ""
                current: parent.current
            }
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
        hints: [{ button: "select", label: qsTr("Open") }, { button: "menu", label: qsTr("Options") }, { button: "back", label: qsTr("Quit") }]
    }
}
