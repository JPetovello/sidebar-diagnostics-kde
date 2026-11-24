import QtQuick

// Original outline-style About icon: a small information glyph in the same
// white/blue visual language as the project's hardware category artwork.
Item {
    id: glyph
    property int pixelSize: 24
    implicitWidth: pixelSize
    implicitHeight: pixelSize
    width: pixelSize
    height: pixelSize

    Rectangle {
        id: ring
        anchors.centerIn: parent
        width: glyph.width * 0.83
        height: glyph.height * 0.83
        radius: width / 2
        color: "transparent"
        border.color: "#e6edf5"
        border.width: Math.max(1.3, glyph.width * 0.075)
    }
    Rectangle {
        width: Math.max(1.8, glyph.width * 0.12)
        height: width
        radius: width / 2
        x: (glyph.width - width) / 2
        y: glyph.height * 0.27
        color: "#67b7f7"
    }
    Rectangle {
        width: Math.max(1.8, glyph.width * 0.12)
        height: glyph.height * 0.28
        radius: width * 0.28
        x: (glyph.width - width) / 2
        y: glyph.height * 0.46
        color: "#e6edf5"
    }
}
