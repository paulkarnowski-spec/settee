import QtQuick

// What the buttons do right now, drawn for whatever the person is holding.
Row {
    id: bar
    property var hints: [] // [{ button: "select" | "back" | "menu" | "play" | "page", label }]
    spacing: 40 * Theme.u
    visible: app.inputMode !== "mouse"

    readonly property var padGlyphs: ({
        "xbox": { select: "A", back: "B", play: "X", menu: "Y" },
        "playstation": { select: "✕", back: "○", play: "□", menu: "△" },
        "nintendo": { select: "A", back: "B", play: "X", menu: "Y" }
    })
    readonly property var keyNames: ({ select: "Enter", back: "Esc", menu: "F10", play: "Space", page: "PgUp / PgDn" })
    function glyph(b) {
        if (app.inputMode === "pad")
            return b === "page" ? "LB / RB" : padGlyphs[app.padStyle][b]
        return keyNames[b]
    }

    Repeater {
        model: bar.hints
        Row {
            required property var modelData
            spacing: 12 * Theme.u
            Rectangle {
                height: 38 * Theme.u
                width: Math.max(height, cap.implicitWidth + 22 * Theme.u)
                radius: app.inputMode === "pad" ? height / 2 : 8 * Theme.u
                color: "transparent"
                border.color: Theme.dim
                border.width: Math.max(1, 2 * Theme.u)
                Text {
                    id: cap
                    anchors.centerIn: parent
                    text: bar.glyph(modelData.button)
                    color: Theme.text
                    font.pixelSize: 20 * Theme.u
                    font.weight: Font.DemiBold
                }
            }
            Text {
                text: modelData.label
                color: Theme.dim
                font.pixelSize: 24 * Theme.u
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
}
