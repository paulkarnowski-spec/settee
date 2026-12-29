import QtQuick

// Text entry that works from the sofa: an on-screen keyboard for the pad,
// ordinary typing for everything else.
FocusScope {
    id: prompt
    property string title
    property string text
    property var fields: []     // [{ label, placeholder, secret }]
    property string button
    property var done
    property bool open: false
    property bool busy: false
    property string error
    property int field: 0
    property Item returnTo
    readonly property bool pad: app.inputMode === "pad"
    visible: open
    anchors.fill: parent

    function ask(spec) {
        title = spec.title; text = spec.text || ""; fields = spec.fields; button = spec.button; done = spec.done
        error = ""; busy = false; field = 0
        keys.reset()
        if (!open) returnTo = root.activeFocusItem
        open = true
        settle()
    }
    function close() { open = false; busy = false; fields = []; if (returnTo) returnTo.forceActiveFocus(); returnTo = null }
    function input() { return inputs.itemAt(field) ? inputs.itemAt(field).input : null }
    function settle() {
        if (!open) return
        if (pad) keys.forceActiveFocus()
        else if (input()) input().forceActiveFocus()
    }
    function submit() {
        if (busy) return
        const values = []
        for (let i = 0; i < fields.length; ++i) values.push(inputs.itemAt(i).input.text)
        if (!values[0].trim()) { error = qsTr("Fill in the first box."); return }
        error = ""
        done(values)
    }
    function advance() {
        if (field + 1 < fields.length) { field++; settle() }
        else submit()
    }
    onPadChanged: settle()

    Rectangle { anchors.fill: parent; color: "#e6080b0e" }
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: {} }

    Column {
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 90 * Theme.u }
        width: 1080 * Theme.u
        spacing: 18 * Theme.u
        Text { text: prompt.title; color: Theme.text; font.pixelSize: 44 * Theme.u; font.weight: Font.Bold }
        Text { width: parent.width; visible: text; text: prompt.text; color: Theme.dim; font.pixelSize: 26 * Theme.u; wrapMode: Text.Wrap }
        Repeater {
            id: inputs
            model: prompt.fields
            Column {
                id: entry
                required property var modelData
                required property int index
                property alias input: edit
                readonly property bool hot: prompt.field === index
                width: parent.width
                spacing: 8 * Theme.u
                Text { text: entry.modelData.label; color: entry.hot ? Theme.text : Theme.dim; font.pixelSize: 23 * Theme.u; font.weight: Font.DemiBold }
                Rectangle {
                    width: parent.width
                    height: 72 * Theme.u
                    radius: 12 * Theme.u
                    color: Theme.raised
                    border.color: entry.hot ? Theme.text : Theme.raisedHigh
                    border.width: Math.max(1, 3 * Theme.u)
                    TextInput {
                        id: edit
                        anchors { fill: parent; leftMargin: 24 * Theme.u; rightMargin: 24 * Theme.u }
                        verticalAlignment: TextInput.AlignVCenter
                        color: Theme.text
                        selectionColor: Theme.lamp
                        selectedTextColor: Theme.ground
                        font.pixelSize: 30 * Theme.u
                        clip: true
                        selectByMouse: true
                        echoMode: entry.modelData.secret ? TextInput.Password : TextInput.Normal
                        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                        onActiveFocusChanged: if (activeFocus) prompt.field = entry.index
                        cursorDelegate: Rectangle { width: Math.max(2, 3 * Theme.u); color: Theme.lamp; visible: entry.hot }
                        Keys.onPressed: e => {
                            e.accepted = true
                            if (e.key === Qt.Key_Escape || e.key === Qt.Key_Back) prompt.close()
                            else if (Theme.isSelect(e.key)) prompt.advance()
                            else if (e.key === Qt.Key_Tab || e.key === Qt.Key_Down) { prompt.field = Math.min(prompt.field + 1, prompt.fields.length - 1); prompt.settle() }
                            else if (e.key === Qt.Key_Backtab || e.key === Qt.Key_Up) { prompt.field = Math.max(prompt.field - 1, 0); prompt.settle() }
                            else e.accepted = false
                        }
                    }
                    Text { anchors { left: parent.left; leftMargin: 24 * Theme.u; verticalCenter: parent.verticalCenter } visible: !edit.text; text: entry.modelData.placeholder || ""; color: "#66737a"; font.pixelSize: 30 * Theme.u }
                }
            }
        }
        Text {
            width: parent.width
            visible: text
            text: prompt.busy ? qsTr("Checking…") : prompt.error
            color: prompt.busy ? Theme.dim : Theme.warn
            font.pixelSize: 26 * Theme.u
            wrapMode: Text.Wrap
        }
        Row {
            visible: !prompt.pad
            spacing: 16 * Theme.u
            PillButton { label: prompt.button; onClicked: prompt.submit() }
            PillButton { label: qsTr("Cancel"); onClicked: prompt.close() }
        }
    }

    FocusScope {
        id: keys
        visible: prompt.pad
        width: 1080 * Theme.u
        height: grid.height
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 110 * Theme.u }
        property bool shift: false
        property bool symbols: false
        property int row: 1
        property int col: 0
        readonly property var letters: ["1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._/"]
        readonly property var marks: ["1234567890", "!@#$%^&*()", "+=[]{}<>|~", "'\"`,;:?\\_/"]
        readonly property var actions: ["shift", "symbols", "space", "delete", "next"]
        readonly property var keyRows: (symbols ? marks : letters).map(r => r.split("").map(c => shift ? c.toUpperCase() : c)).concat([actions])

        function reset() { shift = false; symbols = false; row = 1; col = 0 }
        function press(k) {
            const t = prompt.input()
            if (!t) return
            if (k === "shift") shift = !shift
            else if (k === "symbols") symbols = !symbols
            else if (k === "delete") { if (t.cursorPosition > 0) t.remove(t.cursorPosition - 1, t.cursorPosition) }
            else if (k === "next") prompt.advance()
            else { t.insert(t.cursorPosition, k === "space" ? " " : k); if (shift) shift = false }
        }
        function face(k) {
            return ({ symbols: symbols ? "abc" : "#+=", next: prompt.field + 1 < prompt.fields.length ? qsTr("Next") : prompt.button })[k]
        }
        Column {
            id: grid
            width: parent.width
            spacing: 12 * Theme.u
            Repeater {
                model: keys.keyRows
                Row {
                    id: line
                    required property var modelData
                    required property int index
                    spacing: 12 * Theme.u
                    Repeater {
                        model: line.modelData
                        Rectangle {
                            id: cap
                            required property string modelData
                            required property int index
                            readonly property bool hot: keys.row === line.index && keys.col === index
                            readonly property bool lit: modelData === "shift" && keys.shift || modelData === "symbols" && keys.symbols
                            width: (grid.width - (line.modelData.length - 1) * line.spacing) / line.modelData.length
                            height: 74 * Theme.u
                            radius: 12 * Theme.u
                            color: hot ? Theme.text : Theme.raised
                            Text { anchors.centerIn: parent; visible: !glyph.visible; text: keys.face(cap.modelData) || cap.modelData
                                color: cap.hot ? Theme.ground : Theme.text; font.pixelSize: 30 * Theme.u; font.weight: Font.Medium }
                            Icon { id: glyph; anchors.centerIn: parent; visible: ["shift", "space", "delete"].includes(cap.modelData); name: cap.modelData
                                color: cap.hot ? Theme.ground : cap.lit ? Theme.lamp : Theme.text }
                        }
                    }
                }
            }
        }
        Keys.onPressed: e => {
            e.accepted = true
            const rows = keyRows.length, wide = r => keyRows[r].length
            const to = r => { col = Math.min(wide(r) - 1, Math.floor((col + 0.5) * wide(r) / wide(row))); row = r }
            switch (e.key) {
            case Qt.Key_Left: col = (col + wide(row) - 1) % wide(row); break
            case Qt.Key_Right: col = (col + 1) % wide(row); break
            case Qt.Key_Down: if (row + 1 < rows) to(row + 1); break
            case Qt.Key_Up: if (row > 0) to(row - 1); else if (!e.isAutoRepeat && prompt.field > 0) { prompt.field-- } break
            case Qt.Key_Select: case Qt.Key_Return: case Qt.Key_Enter: if (!e.isAutoRepeat) press(keyRows[row][col]); break
            case Qt.Key_MediaTogglePlayPause: press("delete"); break
            case Qt.Key_Menu: press("next"); break
            case Qt.Key_Back: case Qt.Key_Escape: prompt.close(); break
            default: e.accepted = false
            }
        }
    }
    HintBar {
        visible: prompt.pad
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 40 * Theme.u }
        hints: [{ button: "select", label: qsTr("Type") }, { button: "play", label: qsTr("Delete") },
                { button: "menu", label: prompt.field + 1 < prompt.fields.length ? qsTr("Next box") : prompt.button }, { button: "back", label: qsTr("Cancel") }]
    }
}
