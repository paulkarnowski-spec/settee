import QtQuick
import QtQuick.Window
import Settee

Window {
    id: root
    width: 1280
    height: 720
    minimumWidth: 640
    minimumHeight: 360
    visible: true
    visibility: startFullscreen ? Window.FullScreen : Window.Windowed
    title: core.active && core.current.title ? core.current.title + " – Settee" : "Settee"
    color: "black"

    property string screen: "home"       // what is underneath the player
    readonly property bool hdrOutput: hdr.output
    property bool touched: false         // has anyone pressed anything yet?
    property var trail: []               // folders above the current one: { uri, title, row }

    Binding {
        target: Theme; property: "u"
        value: Math.min(root.width / 1920, root.height / 1080) * (app.settingsRevision, app.setting("scale", 1))
    }

    // ---- actions used by the pages ----
    function toast(m) { note.show(m) }
    function showVolume() { toast(core.muted ? qsTr("Muted") : qsTr("Volume %1%").arg(Math.round(core.volume))) }
    function askQuit() {
        root.choose(qsTr("Quit Settee?"), "", [
            { label: qsTr("Quit"), icon: "power", run: () => Qt.quit() },
            { label: qsTr("Stay"), icon: "back", run: () => {} }])
    }
    function askPower() {
        const o = [{ label: qsTr("Quit Settee"), icon: "x", run: () => Qt.quit() }]
        if (app.canSleep()) o.push({ label: qsTr("Sleep"), icon: "moon", run: () => app.sleepComputer() })
        if (app.canShutDown()) o.push({ label: qsTr("Shut down the computer"), icon: "power", run: () => app.shutDownComputer() })
        o.push({ label: qsTr("Cancel"), icon: "back", run: () => {} })
        root.choose(qsTr("Power"), "", o)
    }
    // An entry for an options menu. `place` is { uri, title, detail, icon }.
    function favouriteOption(place, label) {
        return app.isFavourite(place.uri)
            ? { label: label ? qsTr("Remove %1 from favourites").arg(label) : qsTr("Remove from favourites"), icon: "x",
                run: () => { app.removeFavourite(place.uri); toast(qsTr("Removed from favourites")) } }
            : { label: label ? qsTr("Add %1 to favourites").arg(label) : qsTr("Add to favourites"), icon: "star",
                run: () => { app.addFavourite(place); toast(qsTr("Added to favourites")) } }
    }
    function choose(title, text, options) { dialog.ask(title, text, options) }
    function toggleFullscreen() { visibility = visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen }
    function languageName(code) {
        const known = { eng: "English", en: "English", spa: "Español", es: "Español", fra: "Français", fre: "Français", fr: "Français",
            deu: "Deutsch", ger: "Deutsch", de: "Deutsch", ita: "Italiano", it: "Italiano", por: "Português", pt: "Português",
            nld: "Nederlands", dut: "Nederlands", nl: "Nederlands", pol: "Polski", pl: "Polski", swe: "Svenska", sv: "Svenska",
            nor: "Norsk", dan: "Dansk", fin: "Suomi", rus: "Русский", ru: "Русский", jpn: "日本語", ja: "日本語", kor: "한국어", ko: "한국어",
            zho: "中文", chi: "中文", zh: "中文", ara: "العربية", hin: "हिन्दी", tur: "Türkçe", ces: "Čeština", cze: "Čeština", ukr: "Українська" }
        return known[code.toLowerCase()] || code.toUpperCase()
    }
    function openFolder(uri, title) {
        touched = true
        const page = browserPage.item
        const next = trail.slice()
        if (screen === "browser" && next.length) next[next.length - 1].row = page.currentRow
        next.push({ uri: uri, title: title, row: 0 })
        trail = next
        enter()
    }
    function enter() {
        const here = trail[trail.length - 1]
        browserPage.active = false   // a fresh page starts at the top
        screen = "browser"
        browserPage.active = true
        browserPage.item.title = here.title
        browserPage.item.restoreRow = here.row
        files.open(here.uri)
        focusScreen()
    }
    function goBack() {
        if (screen === "browser" && trail.length > 1) {
            trail = trail.slice(0, -1)
            enter()
        } else {
            trail = []
            screen = "home"
            focusScreen()
        }
    }
    // Deferred, because a page can't take focus until the bindings that make it
    // visible and enabled have run.
    function focusScreen() { Qt.callLater(placeFocus) }
    function placeFocus() {
        if (dialog.open || prompt.open) return
        if (core.active) playerPage.forceActiveFocus()
        else if (screen === "home") homePage.firstFocus()
        else if (screen === "browser") browserPage.item.forceActiveFocus()
        else settingsPage.forceActiveFocus()
    }
    function promptShare() {
        prompt.ask({
            title: qsTr("Add a network folder"),
            text: Qt.platform.os === "windows"
                ? qsTr("Type the computer's name and folder, like nas/films. Just the name lists everything it shares. Windows saves the password, not Settee.")
                : qsTr("Mount the share first, then enter the folder it's mounted at."),
            fields: Qt.platform.os === "windows"
                ? [{ label: qsTr("Address"), placeholder: "nas/films" }, { label: qsTr("User name (if it needs one)") }, { label: qsTr("Password"), secret: true }]
                : [{ label: qsTr("Folder"), placeholder: "/mnt/films" }],
            button: qsTr("Add"),
            done: v => { prompt.busy = true; app.addShare(v[0], v[1] || "", v[2] || "") }
        })
    }
    function promptUrl() {
        prompt.ask({
            title: qsTr("Open an address"),
            fields: [{ label: qsTr("Address"), placeholder: "https://" }],
            button: qsTr("Play"),
            done: v => { prompt.close(); core.playUrl(/^[a-z][a-z0-9+.-]*:\/\//i.test(v[0].trim()) ? v[0].trim() : "https://" + v[0].trim()) }
        })
    }
    function applySettings() {
        hdr.mode = app.setting("hdrMode", "auto")
        hdr.peak = app.setting("hdrPeak", 0)
        core.rtxUpscale = app.setting("rtxUpscale", false)
        core.rtxHdr = app.setting("rtxHdr", false)
        core.autoplayNext = app.setting("autoplayNext", true)
        core.set("hwdec", app.setting("hwdec", true) ? "auto-safe" : "no")
        core.set("alang", app.setting("audioLang", ""))
        const sub = app.setting("subLang", "")
        core.subtitlesOff = sub === "off"
        core.set("slang", sub === "off" ? "" : sub)
        core.set("audio-spdif", app.setting("passthrough", false) ? "ac3,eac3,dts,dts-hd,truehd" : "")
    }
    Component.onCompleted: {
        files.sort = app.setting("sort", "name")
        applySettings()
        const dev = app.setting("audioDevice", "auto")
        if (dev !== "auto") core.set("audio-device", dev)
        focusScreen()
    }
    // Drives, shares and servers may arrive after the first frame.
    onActiveChanged: if (active && screen === "home") app.refreshPlaces()

    Connections {
        target: app
        // The first list of places arrives just after the window does.
        function onPlacesChanged() { if (!root.touched && root.screen === "home") root.focusScreen() }
        function onSettingsChanged() { root.applySettings() }
        function onPowerFailed(message) { root.toast(message) }
        function onShareChecked(ok, message) {
            if (!prompt.open) return
            prompt.busy = false
            if (ok) { prompt.close(); root.openFolder(message, message.split("/").pop()) }
            else prompt.error = message
        }
        function onOpenRequested(targets) {
            root.raise(); root.requestActivate()
            if (targets.length === 1) core.playUrl(targets[0])
            else if (targets.length) core.play(targets.map(t => ({ url: t, id: t, title: t.split(/[\\/]/).pop(), kind: 1 })), 0)
        }
    }
    Connections { // a favourite can be opened before its server has been found
        target: dlna
        function onServersChanged() { if (root.screen === "browser" && files.error && files.uri.startsWith("dlna://")) files.open(files.uri) }
    }
    Connections {
        target: core
        function onActiveChanged() { root.focusScreen() }
        function onFailed(message) { root.toast(message) }
    }

    MpvItem { anchors.fill: parent; player: core; hdr: root.hdrOutput }

    // The interface is drawn for an ordinary screen. When the window is HDR it goes
    // through a texture, so that one shader can convert all of it.
    Item {
    id: ui
    anchors.fill: parent
    layer.enabled: root.hdrOutput
    layer.effect: ShaderEffect { fragmentShader: "qrc:/shaders/hdr.frag.qsb" }

    Rectangle {
        id: shell
        anchors.fill: parent
        color: Theme.ground
        visible: !core.active

        HomePage {
            id: homePage
            anchors.fill: parent
            visible: root.screen === "home"
            enabled: visible
            onOpenPlace: (uri, title) => { root.trail = []; root.openFolder(uri, title) }
            onPlayRecent: e => core.play([e], 0)
            onSettingsRequested: { root.screen = "settings"; root.focusScreen() }
        }
        Loader {
            id: browserPage
            anchors.fill: parent
            active: false
            visible: root.screen === "browser"
            sourceComponent: BrowserPage {
                onBack: root.goBack()
                onOpenFolder: (uri, title) => root.openFolder(uri, title)
                onPlayRow: row => { const q = files.queueFrom(row); core.play(q.items, q.index) }
            }
        }
        SettingsPage {
            id: settingsPage
            anchors.fill: parent
            visible: root.screen === "settings"
            enabled: visible
            onBack: root.goBack()
        }
    }
    PlayerPage {
        id: playerPage
        anchors.fill: parent
        visible: core.active
        enabled: visible
    }
    DropArea {
        anchors.fill: parent
        onDropped: d => { if (d.hasUrls) app.openRequested(d.urls.map(u => app.urlToPath(u))) }
    }
    ChoiceDialog { id: dialog }
    TextPrompt { id: prompt }
    Toast { id: note }
    } // ui

    // Anything no page wanted ends up here.
    Item {
        id: globalKeys
        parent: root.contentItem
        function handle(e) {
            const k = e.key
            e.accepted = true
            if (k === Qt.Key_F11 || k === Qt.Key_F) toggle(e)
            else if (k === Qt.Key_Q && (e.modifiers & Qt.ControlModifier)) Qt.quit()
            else if (k === Qt.Key_O && (e.modifiers & Qt.ControlModifier)) root.promptUrl()
            else if ((k === Qt.Key_Space || k === Qt.Key_MediaTogglePlayPause || k === Qt.Key_MediaPlay || k === Qt.Key_MediaPause) && core.active) { if (!e.isAutoRepeat) core.togglePause() }
            else if (k === Qt.Key_MediaStop) core.stop()
            else if (k === Qt.Key_VolumeUp || k === Qt.Key_Plus || k === Qt.Key_Equal) { core.setVolume(core.volume + 5); volumeNote.restart() }
            else if (k === Qt.Key_VolumeDown || k === Qt.Key_Minus) { core.setVolume(core.volume - 5); volumeNote.restart() }
            else if (k === Qt.Key_VolumeMute || k === Qt.Key_M) { core.toggleMute(); volumeNote.restart() }
            else if (Theme.isBack(k) && root.screen === "home" && !core.active && !e.isAutoRepeat)
                root.askQuit()
            else e.accepted = false
        }
        function toggle(e) { if (!e.isAutoRepeat) root.toggleFullscreen() }
        Timer { id: volumeNote; interval: 40; onTriggered: root.showVolume() }
    }
    onActiveFocusItemChanged: if (app.inputMode === "mouse") touched = true
    contentItem.Keys.onPressed: e => globalKeys.handle(e)
}
