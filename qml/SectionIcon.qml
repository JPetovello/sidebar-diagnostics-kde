import QtQuick

// Section PNGs are bundled; matching SVG source drawings ship in the source archive.
// The standard Settings window uses the raster artwork. Under KWin's
// transparent layer-shell surface, WReX rendered the raster image as almost
// solid white. Use basic Qt Quick geometry in that surface: no image texture,
// no system icon theme, and no additional QML dependency.
Item {
    id: icon
    property string iconName: "cpu"
    property int pixelSize: 20
    property bool usePrimitiveStrokes: false
    width: pixelSize
    height: pixelSize

    Accessible.role: Accessible.Graphic
    Accessible.name: iconName + " section icon"

    Loader {
        anchors.fill: parent
        active: !icon.usePrimitiveStrokes
        sourceComponent: Image {
            source: "qrc:/sidebar/icons/" + icon.iconName + ".png"
            fillMode: Image.PreserveAspectFit
            sourceSize: Qt.size(144, 144)
            smooth: true
            mipmap: true
        }
    }

    // All glyph coordinates follow the existing bundled 24x24 SVG drawings.
    // Rectangles with transparent interiors and white borders are rendered by
    // Qt Quick directly, bypassing the troublesome layer-shell image path.
    Item {
        id: geometry
        visible: icon.usePrimitiveStrokes
        width: 24
        height: 24
        anchors.centerIn: parent
        scale: Math.max(0.5, icon.pixelSize / 24)
        Loader {
            anchors.fill: parent
            active: icon.usePrimitiveStrokes
            sourceComponent: icon.iconName === "cpu" ? cpuGlyph
                             : icon.iconName === "ram" ? ramGlyph
                             : icon.iconName === "gpu" ? gpuGlyph
                             : icon.iconName === "disk" ? diskGlyph
                             : icon.iconName === "network" ? networkGlyph
                             : null
        }
    }

    component Outline: Rectangle {
        color: "transparent"
        border.color: "#ffffff"
        border.width: 1.7
        radius: 1.5
        antialiasing: true
    }
    component Stroke: Rectangle {
        color: "#ffffff"
        radius: Math.min(width, height) / 2
        antialiasing: true
    }

    Component {
        id: cpuGlyph
        Item {
            width: 24; height: 24
            Outline { x: 5.5; y: 5.5; width: 13; height: 13; radius: 2 }
            Outline { x: 9; y: 9; width: 6; height: 6; radius: 0.6 }
            Stroke { x: 8.15; y: 2.5; width: 1.7; height: 3 }
            Stroke { x: 14.15; y: 2.5; width: 1.7; height: 3 }
            Stroke { x: 8.15; y: 18.5; width: 1.7; height: 3 }
            Stroke { x: 14.15; y: 18.5; width: 1.7; height: 3 }
            Stroke { x: 2.5; y: 8.15; width: 3; height: 1.7 }
            Stroke { x: 2.5; y: 14.15; width: 3; height: 1.7 }
            Stroke { x: 18.5; y: 8.15; width: 3; height: 1.7 }
            Stroke { x: 18.5; y: 14.15; width: 3; height: 1.7 }
        }
    }
    Component {
        id: ramGlyph
        Item {
            width: 24; height: 24
            Outline { x: 2; y: 7; width: 20; height: 10; radius: 1.6 }
            Outline { x: 5; y: 9.8; width: 3.5; height: 4.5; radius: 0.4 }
            Outline { x: 10.25; y: 9.8; width: 3.5; height: 4.5; radius: 0.4 }
            Outline { x: 15.5; y: 9.8; width: 3.5; height: 4.5; radius: 0.4 }
            Stroke { x: 4.15; y: 17; width: 1.7; height: 2 }
            Stroke { x: 8.15; y: 17; width: 1.7; height: 2 }
            Stroke { x: 12.15; y: 17; width: 1.7; height: 2 }
            Stroke { x: 16.15; y: 17; width: 1.7; height: 2 }
            Stroke { x: 1; y: 11.15; width: 1; height: 1.7 }
        }
    }
    Component {
        id: gpuGlyph
        Item {
            width: 24; height: 24
            Outline { x: 3; y: 6; width: 18; height: 12; radius: 1.5 }
            Outline { x: 6; y: 9; width: 6; height: 6; radius: 3 }
            Outline { x: 13; y: 9; width: 6; height: 6; radius: 3 }
            Stroke { x: 8.3; y: 11.3; width: 1.4; height: 1.4 }
            Stroke { x: 15.3; y: 11.3; width: 1.4; height: 1.4 }
            Stroke { x: 6; y: 18; width: 1.7; height: 2 }
            Stroke { x: 6; y: 19.15; width: 11; height: 1.7 }
            Stroke { x: 15.3; y: 18; width: 1.7; height: 2 }
            Stroke { x: 1.5; y: 8.15; width: 1.5; height: 1.7 }
            Stroke { x: 1.5; y: 14.15; width: 1.5; height: 1.7 }
            Outline { x: 20.5; y: 10; width: 2; height: 4; radius: 0 }
        }
    }
    Component {
        id: diskGlyph
        Item {
            width: 24; height: 24
            Outline { x: 3; y: 4; width: 18; height: 16; radius: 2 }
            Outline { x: 7.5; y: 6.75; width: 9; height: 9; radius: 4.5 }
            Outline { x: 11; y: 10.25; width: 2; height: 2; radius: 1 }
            Stroke { x: 7; y: 16.65; width: 10; height: 1.7 }
            Stroke { x: 15.75; y: 14.2; width: 2.5; height: 1.7; rotation: 37 }
        }
    }
    Component {
        id: networkGlyph
        Item {
            width: 24; height: 24
            Outline { x: 9.25; y: 2.5; width: 5.5; height: 5; radius: 1 }
            Outline { x: 2.5; y: 16; width: 6; height: 5; radius: 1 }
            Outline { x: 15.5; y: 16; width: 6; height: 5; radius: 1 }
            Stroke { x: 11.15; y: 7.5; width: 1.7; height: 4.85 }
            Stroke { x: 5.5; y: 10.65; width: 13; height: 1.7 }
            Stroke { x: 4.65; y: 11.5; width: 1.7; height: 4.5 }
            Stroke { x: 17.65; y: 11.5; width: 1.7; height: 4.5 }
        }
    }
}
