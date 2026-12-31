import QtQuick

// Everything drawn over the video.
FocusScope {
    id: page
    property bool controls: false
    property string panel: ""    // "", "sub", "audio", "queue", "more", or its "chapters" and "info"
    readonly property bool audioOnly: core.active && !core.hasVideo && !core.buffering
    readonly property bool still: core.current.kind === 3
    readonly property bool shown: controls || audioOnly || (core.paused && !still)
    readonly property bool timeline: core.duration > 0 && !still

    // While seeking, the bar follows the button and the video catches up when
    // it's let go. A NAS can't keep up with a seek for every repeat.
    property real scrub: -1
    readonly property real at: scrub >= 0 ? scrub : core.position

    // Where the seek bar is being pointed at, or -1.
    readonly property real peek: panel || !timeline ? -1 : scrub >= 0 ? scrub
        : seekMouse.containsMouse && app.inputMode === "mouse" ? Math.max(0, Math.min(1, seekMouse.mouseX / seekMouse.width)) * core.duration : -1
    onPeekChanged: if (peek >= 0 && core.hasVideo) preview.request(core.current.url, core.hdrVideo, peek, core.duration)

    function show(focusItem) {
        if (!core.active) return // mpv reports its state at startup, long before there's a video
        controls = true
        hide.restart()
        if (focusItem) focusItem.forceActiveFocus()
        else if (idle.activeFocus) playButton.forceActiveFocus()
    }
    // Has the focus while the controls are hidden. A hidden button would keep it, and
    // its KeyNavigation would swallow the arrows.
    Item { id: idle }
    function nudge(seconds) {
        if (!timeline) return
        scrub = Math.max(0, Math.min(core.duration - 1, at + seconds))
        settle.stop()
        commit.restart()
        hide.restart()
    }
    function openPanel(name, startAt) {
        panel = name
        controls = true
        rows.rows = panelRows()
        rows.reset(startAt)
        rows.forceActiveFocus()
    }
    readonly property var submenus: ({ chapters: qsTr("Chapters"), info: qsTr("About this file") })
    function backFromPanel() { submenus[panel] ? openPanel("more", submenus[panel]) : closePanel() }
    function closePanel() {
        const from = panel
        panel = ""
        show(from === "sub" ? subButton : from === "audio" ? audioButton : from === "queue" ? queueButton : moreButton)
    }

    Timer { id: commit; interval: 280; onTriggered: { core.seekTo(page.scrub); settle.restart() } }
    Timer { id: settle; interval: 700; onTriggered: page.scrub = -1 }
    // Must not fire once the player is gone: taking focus while disabled leaves nothing focused.
    Timer { id: hide; interval: 4000; onTriggered: if (core.active && !page.panel) { page.controls = false; if (!page.shown) idle.forceActiveFocus() } }

    Connections {
        target: core
        function onCurrentChanged() { page.scrub = -1; commit.stop(); page.panel = ""; page.show(playButton) }
        function onPausedChanged() { page.show() }
        function onTracksChanged() { if (page.panel) page.refresh() }
        function onRtxChanged() { if (page.panel === "info" || page.panel === "more") later.restart() }
    }
    Connections {
        target: hdr
        function onChanged() { if (page.panel === "info") page.refresh() }
    }
    // Lift plain-text subtitles clear of the controls.
    onShownChanged: if (core.active) core.set("sub-pos", shown ? 74 : 100)

    // Music gets its artwork instead of an empty screen.
    Rectangle {
        anchors.fill: parent
        visible: page.audioOnly
        color: Theme.ground
        Item {
            id: cover
            width: 460 * Theme.u; height: width
            anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 150 * Theme.u }
            Rectangle { anchors.fill: parent; radius: 16 * Theme.u; color: Theme.raised
                Icon { anchors.centerIn: parent; name: "music"; size: 150 * Theme.u; color: Theme.dim } }
            RoundedImage { anchors.fill: parent; radius: 16 * Theme.u; source: core.current.thumb || "" }
        }
    }

    MouseArea { // under the controls, over the video
        id: surface
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPositionChanged: if (app.inputMode === "mouse") page.show()
        onClicked: m => {
            if (page.panel) page.closePanel()
            else if (m.button === Qt.RightButton) page.openPanel("more")
            else single.restart()
        }
        onDoubleClicked: { single.stop(); root.toggleFullscreen() }
        onWheel: w => { if (page.panel) return; core.setVolume(core.volume + (w.angleDelta.y > 0 ? 5 : -5)); root.showVolume() }
        Timer { id: single; interval: 220; onTriggered: core.togglePause() }
    }

    Icon { // waiting for data
        anchors.centerIn: parent
        name: "loader"
        size: 96 * Theme.u
        opacity: core.waiting ? 1 : 0
        Behavior on opacity { SequentialAnimation { PauseAnimation { duration: 250 } NumberAnimation { duration: 150 } } }
        RotationAnimation on rotation { running: core.waiting; from: 0; to: 360; duration: 1100; loops: Animation.Infinite }
    }

    Item {
        id: overlay
        anchors.fill: parent
        opacity: page.shown || page.scrub >= 0 ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 180 } }

        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 520 * Theme.u
            visible: !page.audioOnly
            gradient: Gradient {
                GradientStop { position: 0; color: "#00080b0e" }
                GradientStop { position: 0.55; color: "#a0080b0e" }
                GradientStop { position: 1; color: "#f0080b0e" }
            }
        }
        Column {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom
                      leftMargin: Theme.margin; rightMargin: Theme.margin; bottomMargin: 62 * Theme.u }
            spacing: 26 * Theme.u

            Column {
                width: parent.width
                spacing: 4 * Theme.u
                opacity: page.peek >= 0 && core.hasVideo && preview.source ? 0 : 1 // the picture goes here
                Behavior on opacity { NumberAnimation { duration: Theme.quick } }
                Text {
                    width: parent.width
                    text: core.current.title || ""
                    color: Theme.text
                    font.pixelSize: 46 * Theme.u
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                    horizontalAlignment: page.audioOnly ? Text.AlignHCenter : Text.AlignLeft
                }
                Text {
                    width: parent.width
                    visible: text
                    text: core.queueSize > 1 ? qsTr("%1 of %2").arg(core.queueIndex + 1).arg(core.queueSize) : ""
                    color: Theme.dim
                    font.pixelSize: 25 * Theme.u
                    horizontalAlignment: page.audioOnly ? Text.AlignHCenter : Text.AlignLeft
                }
            }

            FocusScope { // seek bar
                id: seek
                width: parent.width
                height: 44 * Theme.u
                visible: page.timeline
                Rectangle {
                    id: track
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
                    height: (seekMouse.containsMouse || (seek.activeFocus && app.inputMode !== "mouse") ? 16 : 10) * Theme.u
                    radius: height / 2
                    color: "#55f3efe6"
                    Behavior on height { NumberAnimation { duration: Theme.quick } }
                    Rectangle {
                        width: Math.max(parent.height, parent.width * page.at / Math.max(1, core.duration))
                        height: parent.height; radius: parent.radius
                        color: Theme.lamp
                    }
                    Repeater {
                        model: core.chapters
                        Rectangle {
                            required property var modelData
                            visible: modelData.time > 1
                            x: track.width * modelData.time / Math.max(1, core.duration)
                            width: 4 * Theme.u; height: track.height
                            color: Theme.ground
                        }
                    }
                }
                Rectangle {
                    x: Math.max(0, Math.min(1, page.at / Math.max(1, core.duration))) * track.width - width / 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: 36 * Theme.u; height: width; radius: width / 2
                    color: Theme.text
                    visible: seekMouse.containsMouse || (seek.activeFocus && app.inputMode !== "mouse")
                }
                Item { // what's there, and when that is
                    id: bubble
                    readonly property bool picture: core.hasVideo && preview.source !== ""
                    visible: page.peek >= 0
                    width: picture ? shot.width + 8 * Theme.u : when.width
                    height: picture ? shot.height + 8 * Theme.u : when.height
                    x: Math.max(0, Math.min(track.width - width, page.peek / Math.max(1, core.duration) * track.width - width / 2))
                    y: -height - 14 * Theme.u
                    Rectangle { anchors.fill: parent; visible: bubble.picture; radius: 14 * Theme.u; color: Theme.text }
                    Image {
                        id: shot
                        anchors.centerIn: parent
                        visible: bubble.picture
                        // As wide as fits, but no taller than an ordinary film would be.
                        height: Math.min(400 * Theme.u / preview.aspect, 225 * Theme.u)
                        width: height * preview.aspect
                        source: preview.source
                        cache: false
                    }
                    Rectangle {
                        id: when
                        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: bubble.picture ? 14 * Theme.u : 0 }
                        width: label.width + 28 * Theme.u
                        height: 44 * Theme.u
                        radius: 10 * Theme.u
                        color: "#e010151a"
                        Text {
                            id: label
                            anchors.centerIn: parent
                            text: Theme.time(page.peek)
                            color: Theme.text
                            font.pixelSize: 26 * Theme.u
                            font.weight: Font.DemiBold
                        }
                    }
                }
                MouseArea {
                    id: seekMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    preventStealing: true
                    function to(x) { page.scrub = Math.max(0, Math.min(1, x / width)) * core.duration; settle.stop(); commit.restart(); hide.restart() }
                    onPressed: m => to(m.x)
                    onPositionChanged: m => { if (pressed) to(m.x); else hide.restart() }
                }
                Keys.onPressed: e => {
                    const s = app.setting("seekStep", 10)
                    if (e.key === Qt.Key_Left) { page.nudge(-s); e.accepted = true }
                    else if (e.key === Qt.Key_Right) { page.nudge(s); e.accepted = true }
                    else if (Theme.isSelect(e.key)) { if (!e.isAutoRepeat) core.togglePause(); e.accepted = true }
                }
                KeyNavigation.down: playButton
            }

            Item {
                width: parent.width
                height: 88 * Theme.u
                Row {
                    spacing: 16 * Theme.u
                    anchors.verticalCenter: parent.verticalCenter
                    PillButton { id: prevButton; icon: "skip-back"; visible: !page.still || core.queueSize > 1; anchors.verticalCenter: parent.verticalCenter
                        onClicked: core.previous(); KeyNavigation.right: playButton; KeyNavigation.up: seek }
                    PillButton { id: playButton; big: true; focus: true; visible: !page.still; icon: core.paused ? "play" : "pause"
                        onClicked: core.togglePause(); KeyNavigation.right: nextButton; KeyNavigation.up: seek }
                    PillButton { id: nextButton; icon: "skip-forward"; visible: core.queueIndex + 1 < core.queueSize; anchors.verticalCenter: parent.verticalCenter
                        onClicked: core.next(); KeyNavigation.right: subButton; KeyNavigation.up: seek }
                    Text {
                        visible: page.timeline
                        anchors.verticalCenter: parent.verticalCenter
                        leftPadding: 18 * Theme.u
                        text: Theme.time(page.at) + "  /  " + Theme.time(core.duration)
                        color: Theme.text
                        font.pixelSize: 27 * Theme.u
                        font.weight: Font.Medium
                    }
                }
                Row {
                    spacing: 16 * Theme.u
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    PillButton { id: subButton; icon: "captions"; label: qsTr("Subtitles"); visible: core.hasVideo && !page.still
                        onClicked: page.openPanel("sub"); KeyNavigation.right: audioButton; KeyNavigation.up: seek }
                    PillButton { id: audioButton; icon: "audio"; label: qsTr("Audio"); visible: !page.still
                        onClicked: page.openPanel("audio"); KeyNavigation.right: queueButton; KeyNavigation.up: seek }
                    PillButton { id: queueButton; icon: "queue"; visible: core.queueSize > 1
                        onClicked: page.openPanel("queue"); KeyNavigation.right: moreButton; KeyNavigation.up: seek }
                    PillButton { id: moreButton; icon: "sliders"; onClicked: page.openPanel("more"); KeyNavigation.up: seek }
                    PillButton { id: fsButton; icon: "maximize"; visible: app.inputMode === "mouse"; onClicked: root.toggleFullscreen() }
                }
            }
        }
        PillButton { // for the mouse; pads and keyboards have Back
            x: Theme.margin; y: 48 * Theme.u
            icon: "back"
            visible: app.inputMode === "mouse"
            onClicked: core.stop()
        }
    }

    Rectangle { // side panel
        id: side
        width: 640 * Theme.u
        anchors { top: parent.top; bottom: parent.bottom }
        x: page.panel ? parent.width - width : parent.width
        visible: x < parent.width
        color: "#f5151b21"
        Behavior on x { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: {} } // nothing gets through to the video
        PillButton {
            id: panelBack
            x: 40 * Theme.u; y: 50 * Theme.u
            icon: "back"
            visible: !!page.submenus[page.panel]
            activeFocusOnTab: false
            onClicked: page.backFromPanel()
        }
        Text {
            id: panelTitle
            x: (panelBack.visible ? 130 : 54) * Theme.u; y: 60 * Theme.u
            text: page.submenus[page.panel] || ({ sub: qsTr("Subtitles"), audio: qsTr("Audio"), queue: qsTr("Up next"), more: qsTr("Picture and playback") })[page.panel] || ""
            color: Theme.text
            font.pixelSize: 40 * Theme.u
            font.weight: Font.Bold
        }
        TrackPanel {
            id: rows
            anchors { left: parent.left; right: parent.right; top: panelTitle.bottom; bottom: parent.bottom
                      margins: 32 * Theme.u; bottomMargin: 50 * Theme.u }
        }
    }

    function refresh() { rows.rows = panelRows() }
    Timer { id: later; interval: 60; onTriggered: page.refresh() } // mpv applies changes asynchronously
    function put(prop, value) { core.set(prop, value); later.restart() }
    function stepper(label, prop, step, lo, hi, text, neutral) {
        const v = core.get(prop) || 0
        const go = d => put(prop, Math.max(lo, Math.min(hi, Math.round((v + d) * 100) / 100)))
        return { label: label, value: text(v), less: () => go(-step), more: () => go(step), run: () => put(prop, neutral) }
    }
    function trackName(t) {
        const lang = t.lang && t.lang !== "und" ? root.languageName(t.lang) : ""
        return [lang, t.title].filter(s => s).filter((s, i, a) => a.indexOf(s) === i).join(" – ") || qsTr("Track %1").arg(t.id)
    }
    function trackDetail(t) {
        const d = []
        if (t.codec) d.push(({ hdmv_pgs_subtitle: "PGS", dvd_subtitle: "VobSub", subrip: "SRT" })[t.codec] || t.codec.toUpperCase())
        if (t["demux-channel-count"]) d.push(({ 1: qsTr("Mono"), 2: qsTr("Stereo"), 6: "5.1", 8: "7.1" })[t["demux-channel-count"]] || qsTr("%1 channels").arg(t["demux-channel-count"]))
        if (t.forced) d.push(qsTr("Forced"))
        if (t["hearing-impaired"]) d.push(qsTr("For hearing impaired"))
        if (t.external) d.push(qsTr("Separate file"))
        return d.join("  ·  ")
    }
    function panelRows() {
        const r = []
        const secs = v => (v > 0 ? "+" : "") + v.toFixed(1) + " s"
        const pick = (type, prop) => {
            for (const t of core.tracks) if (t.type === type && !t.albumart)
                r.push({ label: trackName(t), detail: trackDetail(t), on: t.selected === true, run: () => { core.selectTrack(type, t.id); later.restart() } })
        }
        if (panel === "sub") {
            r.push({ label: qsTr("Off"), on: !core.tracks.some(t => t.type === "sub" && t.selected), run: () => core.selectTrack("sub", 0) })
            pick("sub")
            r.push({ header: qsTr("Adjust") })
            r.push(stepper(qsTr("Timing"), "sub-delay", 0.1, -600, 600, secs, 0))
            r.push(stepper(qsTr("Size"), "sub-scale", 0.1, 0.4, 3, v => Math.round(v * 100) + "%", 1))
        } else if (panel === "audio") {
            pick("audio")
            r.push({ header: qsTr("Adjust") })
            r.push(stepper(qsTr("Volume"), "volume", 5, 0, 130, v => Math.round(v) + "%", 100))
            r.push(stepper(qsTr("Timing"), "audio-delay", 0.05, -10, 10, v => (v > 0 ? "+" : "") + Math.round(v * 1000) + " ms", 0))
            const night = String(core.get("af") ? JSON.stringify(core.get("af")) : "").includes("night")
            r.push({ label: qsTr("Night mode"), detail: qsTr("Quieter explosions, clearer voices"), on: night,
                     run: () => { core.command(night ? ["af", "remove", "@night"] : ["af", "add", "@night:lavfi=[dynaudnorm=f=250:g=15:p=0.7]"]); later.restart() } })
            r.push({ header: qsTr("Play through") })
            const dev = core.get("audio-device")
            for (const d of core.get("audio-device-list") || [])
                r.push({ label: d.name === "auto" ? qsTr("System default") : d.description, on: d.name === dev,
                         run: () => { put("audio-device", d.name); app.setSetting("audioDevice", d.name) } })
        } else if (panel === "queue") {
            core.queue.forEach((e, i) => r.push({ label: e.title, detail: e.detail, on: i === core.queueIndex, run: () => core.jump(i) }))
        } else if (panel === "more") {
            r.push(stepper(qsTr("Speed"), "speed", 0.1, 0.3, 4, v => v.toFixed(1) + "×", 1))
            const shapes = [["-1", qsTr("Original")], ["16:9", "16:9"], ["4:3", "4:3"], ["2.35:1", "2.35:1"]]
            const i = Math.max(0, shapes.findIndex(s => s[0] === aspect))
            const shape = d => { aspect = shapes[(i + d + shapes.length) % shapes.length][0]; put("video-aspect-override", aspect) }
            if (core.hasVideo) {
                r.push({ label: qsTr("Shape"), value: shapes[i][1], less: () => shape(-1), more: () => shape(1), run: () => shape(1) })
                const fill = core.get("panscan") > 0
                r.push({ label: qsTr("Fill the screen"), detail: qsTr("Crops the edges instead of showing bars"), on: fill, run: () => put("panscan", fill ? 0 : 1) })
                const de = core.get("deinterlace") === true || core.get("deinterlace") === "yes"
                r.push({ label: qsTr("Deinterlace"), detail: qsTr("For old TV recordings with comb lines"), on: de, run: () => put("deinterlace", !de) })
                r.push(stepper(qsTr("Brightness"), "brightness", 5, -100, 100, v => v, 0))
                if (core.rtxOffered) {
                    r.push({ label: qsTr("RTX upscaling"), on: core.rtxUpscale, run: () => app.setSetting("rtxUpscale", !core.rtxUpscale) })
                    if (!core.hdrVideo && (hdr.output || hdr.supported && hdr.mode === "auto"))
                        r.push({ label: qsTr("RTX HDR"), on: core.rtxHdr, run: () => app.setSetting("rtxHdr", !core.rtxHdr) })
                }
                r.push({ label: qsTr("Save a screenshot"), run: () => { core.command(["screenshot", "subtitles"]); root.toast(qsTr("Saved to your Pictures folder.")) } })
            }
            const loop = core.get("loop-file")
            const looping = loop === "inf" || loop === true
            r.push({ label: qsTr("Repeat this file"), on: looping, run: () => put("loop-file", looping ? "no" : "inf") })
            if (core.chapters.length > 1) {
                r.push({ label: submenus.chapters, value: String(core.chapters.length), opens: true, run: () => openPanel("chapters") })
            }
            r.push({ label: submenus.info, opens: true, run: () => openPanel("info") })
        } else if (panel === "chapters") {
            const now = core.get("chapter")
            core.chapters.forEach((c, n) => r.push({ label: c.title || qsTr("Chapter %1").arg(n + 1), detail: Theme.time(c.time), on: n === now,
                                                     run: () => { core.seekTo(c.time); closePanel() } }))
        } else if (panel === "info") {
            const add = (label, detail) => { if (detail) r.push({ label: label, detail: detail, full: true }) }
            if (core.hasVideo) {
                add(core.hdrVideo ? qsTr("HDR: %1").arg(hdr.output ? qsTr("on") : qsTr("not showing")) : qsTr("HDR"),
                    core.hdrVideo ? hdr.explanation : qsTr("This isn't an HDR video."))
                if (hdr.offered) add(qsTr("Screen"), hdr.screenInfo)
                if (core.rtxOffered) add(qsTr("RTX Video"), core.rtxStatus)
            }
            for (const d of core.mediaDetails()) add(d.label, d.detail)
        }
        return r
    }
    property string aspect: "-1"

    Keys.onPressed: e => {
        const k = e.key, step = app.setting("seekStep", 10)
        e.accepted = true
        if (Theme.isBack(k)) {
            if (panel) backFromPanel()
            else if (controls && !core.paused && !audioOnly) { controls = false; idle.forceActiveFocus() }
            else core.stop()
        }
        else if (Theme.isMenu(k)) panel ? closePanel() : openPanel("more")
        else if (panel) e.accepted = false
        else if (k === Qt.Key_AudioRewind) nudge(-60)
        else if (k === Qt.Key_AudioForward) nudge(60)
        else if (k === Qt.Key_PageUp && core.chapters.length) core.command(["add", "chapter", "-1"])
        else if (k === Qt.Key_PageDown && core.chapters.length) core.command(["add", "chapter", "1"])
        else if (k === Qt.Key_MediaNext || k === Qt.Key_N) core.next()
        else if (k === Qt.Key_MediaPrevious || k === Qt.Key_P) core.previous()
        else if (k === Qt.Key_Info || k === Qt.Key_I) { if (!shown) show(playButton); else { controls = false; if (!shown) idle.forceActiveFocus() } }
        else if (k === Qt.Key_V || k === Qt.Key_S) openPanel("sub")
        else if (k === Qt.Key_B || k === Qt.Key_A) openPanel("audio")
        else if (k === Qt.Key_BracketLeft) { core.set("speed", Math.max(0.3, core.speed - 0.1)); root.toast(qsTr("Speed %1×").arg((core.speed - 0.1).toFixed(1))) }
        else if (k === Qt.Key_BracketRight) { core.set("speed", Math.min(4, core.speed + 0.1)); root.toast(qsTr("Speed %1×").arg((core.speed + 0.1).toFixed(1))) }
        else if (!shown && (k === Qt.Key_Left || k === Qt.Key_Right))
            still ? (k === Qt.Key_Left ? core.jump(core.queueIndex - 1) : core.next()) : nudge(k === Qt.Key_Left ? -step : step)
        else if (!shown && (k === Qt.Key_Up || k === Qt.Key_Down)) show(playButton)
        else if (!shown && Theme.isSelect(k)) { if (!e.isAutoRepeat) { still ? show(moreButton) : core.togglePause(); show(playButton) } }
        else e.accepted = false
        if (shown) hide.restart()
    }
}
