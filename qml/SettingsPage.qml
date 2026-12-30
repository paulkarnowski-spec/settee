import QtQuick

FocusScope {
    id: page
    signal back
    readonly property var languages: [["", qsTr("As the file has it")], ["eng,en", "English"], ["spa,es", "Español"], ["fra,fre,fr", "Français"],
        ["deu,ger,de", "Deutsch"], ["ita,it", "Italiano"], ["por,pt", "Português"], ["nld,dut,nl", "Nederlands"], ["pol,pl", "Polski"],
        ["swe,sv", "Svenska"], ["rus,ru", "Русский"], ["jpn,ja", "日本語"], ["kor,ko", "한국어"], ["zho,chi,zh", "中文"]]

    function toggle(label, detail, key, fallback) {
        const v = app.setting(key, fallback)
        return { label: label, detail: detail, value: v ? qsTr("On") : qsTr("Off"), run: () => app.setSetting(key, !v) }
    }
    function choice(label, detail, key, fallback, options) {
        const v = app.setting(key, fallback)
        const i = Math.max(0, options.findIndex(o => o[0] == v))
        const go = d => app.setSetting(key, options[(i + d + options.length) % options.length][0])
        return { label: label, detail: detail, value: options[i][1], less: () => go(-1), more: () => go(1), run: () => go(1) }
    }
    readonly property var rows: {
        app.settingsRevision // rebuild when anything changes
        return [
            { header: qsTr("Playback") },
            toggle(qsTr("Play the next file automatically"), qsTr("Carries on through the folder when something ends"), "autoplayNext", true),
            choice(qsTr("Skip distance"), qsTr("Left and right while watching"), "seekStep", 10, [[5, "5 s"], [10, "10 s"], [15, "15 s"], [30, "30 s"]]),
            toggle(qsTr("Hardware decoding"), qsTr("Turn off if you see blocks or a green picture"), "hwdec", true),
            { header: qsTr("Languages") },
            choice(qsTr("Preferred audio"), "", "audioLang", "", languages),
            choice(qsTr("Preferred subtitles"), "", "subLang", "", [languages[0], ["off", qsTr("Always off")]].concat(languages.slice(1))),
            { header: qsTr("Sound") },
            toggle(qsTr("Pass surround sound to the receiver"), qsTr("Sends Dolby and DTS untouched. Needs a receiver or soundbar that decodes them"), "passthrough", false),
            { header: qsTr("Screen") },
            toggle(qsTr("Start full screen"), "", "startFullscreen", true),
        ].concat(hdr.offered ? [
            choice(qsTr("HDR"), hdr.supported ? (core.rtxOffered ? qsTr("Automatic also turns the TV's HDR on for RTX HDR") : qsTr("Automatic turns the TV's HDR on for HDR films, then off again")) : qsTr("This screen doesn't report HDR support"), "hdrMode", "auto",
                [["auto", qsTr("Automatic")]].concat(core.rtxOffered || app.setting("hdrMode", "auto") === "film" ? [["film", qsTr("HDR films only")]] : [], [["follow", qsTr("Same as Windows")], ["off", qsTr("Off")]])),
            choice(qsTr("HDR brightness limit"), qsTr("Brighter highlights are eased down to fit. Use your TV's peak if you know it"), "hdrPeak", 0,
                [[0, qsTr("Automatic")], [400, "400"], [600, "600"], [800, "800"], [1000, "1000"], [1500, "1500"], [2000, "2000"], [4000, "4000"], [10000, qsTr("Leave it to the TV")]])
        ] : []).concat(core.rtxOffered ? [
            toggle(qsTr("RTX upscaling"), qsTr("Sharpens video smaller than the screen. Turn on RTX video enhancement in the NVIDIA app too"), "rtxUpscale", false),
            toggle(qsTr("RTX HDR"), hdr.supported ? qsTr("Turns ordinary video into HDR") : qsTr("This screen doesn't report HDR support"), "rtxHdr", false)
        ] : []).concat([
            choice(qsTr("Interface size"), "", "scale", 1, [[0.85, qsTr("Small")], [1, qsTr("Normal")], [1.15, qsTr("Large")], [1.3, qsTr("Largest")]]),
            { header: qsTr("Settee") },
            { label: qsTr("Add to Steam"), detail: qsTr("Puts Settee in your library so it opens from Big Picture"), run: () => root.toast(app.addToSteam()) },
            { label: qsTr("Clear watch history"), detail: qsTr("Forgets every resume position"), run: () => root.choose(qsTr("Clear watch history?"), qsTr("Settee will forget where you stopped in every file."), [
                { label: qsTr("Keep it"), icon: "back", run: () => {} }, { label: qsTr("Clear history"), icon: "trash", run: () => { history.clear(); root.toast(qsTr("History cleared.")) } }]) },
            { label: qsTr("Version"), value: Qt.application.version }
        ])
    }
    PillButton {
        id: backButton
        x: Theme.margin; y: 46 * Theme.u
        icon: "back"
        onClicked: page.back()
        Keys.onDownPressed: list.forceActiveFocus()
    }
    Text {
        anchors { left: backButton.right; leftMargin: 30 * Theme.u; verticalCenter: backButton.verticalCenter }
        text: qsTr("Settings")
        color: Theme.text
        font.pixelSize: 44 * Theme.u
        font.weight: Font.Bold
    }
    TrackPanel {
        id: list
        focus: true
        rows: page.rows
        width: Math.min(1180 * Theme.u, parent.width - 2 * Theme.margin)
        anchors { horizontalCenter: parent.horizontalCenter; top: backButton.bottom; topMargin: 24 * Theme.u; bottom: parent.bottom; bottomMargin: 100 * Theme.u }
        Keys.onUpPressed: e => { if (!step(-1) && !e.isAutoRepeat) backButton.forceActiveFocus() }
    }
    HintBar {
        anchors { right: parent.right; rightMargin: Theme.margin; bottom: parent.bottom; bottomMargin: 34 * Theme.u }
        hints: [{ button: "select", label: qsTr("Change") }, { button: "back", label: qsTr("Back") }]
    }
    Keys.onPressed: e => { if (Theme.isBack(e.key)) { page.back(); e.accepted = true } }
}
