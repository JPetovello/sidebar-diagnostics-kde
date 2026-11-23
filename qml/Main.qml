import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: sidebar
    visible: false
    width: dock.panelWidth
    height: 820
    minimumWidth: 220
    maximumWidth: 600
    title: "Sidebar Diagnostics for Linux · v0.0.19"
    // A transparent window surface is necessary for genuinely separated, floating cards.
    color: "transparent"
    background: Rectangle { color: sidebar.barBackgroundColor }
    palette.window: "#111923"
    palette.windowText: "#e6edf5"
    palette.button: "#26374b"
    palette.buttonText: "#e6edf5"
    palette.base: "#182331"
    palette.text: "#e6edf5"
    palette.highlight: "#67b7f7"
    property color surfaceColor: Qt.rgba(27/255, 41/255, 57/255, dock.cardOpacity/100)
    property color barBackgroundColor: dock.appearanceMode === "solid" ? "#111923" :
                                        dock.appearanceMode === "translucent" ? Qt.rgba(17/255, 25/255, 35/255, dock.backgroundOpacity/100) :
                                        "transparent"
    property color headerBackgroundColor: dock.appearanceMode === "solid" ? "#162233" :
                                           dock.appearanceMode === "translucent" ? Qt.rgba(22/255, 34/255, 51/255, dock.backgroundOpacity/100) :
                                           "transparent"
    property color cardBorderColor: Qt.rgba(51/255, 70/255, 88/255, dock.cardOpacity/100)
    property color borderColor: "#334658"
    property color foregroundColor: dock.textColor
    property color secondaryColor: dock.textColor
    property color accentColor: "#67b7f7"

    MonitorSettingsWindow {
        id: settingsWindow
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(72, 2 * dock.fontPixelSize + 38)
            color: sidebar.headerBackgroundColor
            RowLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 6
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        renderType: Text.NativeRendering
                        text: "SIDEBAR DIAGNOSTICS"
                        color: sidebar.foregroundColor
                        font.bold: true
                        font.pixelSize: dock.fontPixelSize + 3
                        font.family: dock.fontFamily
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Text {
                        renderType: Text.NativeRendering
                        text: "LINUX  ·  v0.0.19  ·  DEVELOPMENT"
                        color: sidebar.secondaryColor
                        font.pixelSize: Math.max(9, dock.fontPixelSize - 1)
                        font.family: dock.fontFamily
                        Layout.fillWidth: true
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: dock.appearanceMode === "floating" ? "transparent" : sidebar.cardBorderColor }

        ListView {
            id: sensorList
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: groupedSensors
            clip: true
            spacing: 7
            topMargin: 8
            bottomMargin: 8
            leftMargin: 8
            rightMargin: 8
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            // Rows are actual hardware sections. Removing a metric changes
            // implicitHeight; removing a section removes its model row entirely.
            // Nothing retains a hidden metric's former card height.
            delegate: Rectangle {
                id: groupCard
                required property string groupId
                required property string sectionTitle
                required property string hardwareName
                required property var readings
                required property var summaryHistory
                width: sensorList.width - sensorList.leftMargin - sensorList.rightMargin
                implicitHeight: groupLayout.implicitHeight + 20
                color: sidebar.surfaceColor
                radius: 7
                border.width: 1
                border.color: sidebar.cardBorderColor

                ColumnLayout {
                    id: groupLayout
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 10
                    spacing: 5

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 7
                        // Keep the icon immediately to the LEFT of its heading,
                        // including when the user selects right-aligned text.
                        Item { Layout.fillWidth: true; visible: dock.textAlignment === "right" }
                        SectionIcon {
                            iconName: groupCard.groupId
                            // A raster image becomes a white blob on WReX's
                            // transparent layer-shell surface. Draw the same
                            // bundled glyph geometry using Qt Quick primitives.
                            usePrimitiveStrokes: true
                            pixelSize: dock.sectionIconSize
                            Layout.preferredWidth: dock.sectionIconSize
                            Layout.preferredHeight: dock.sectionIconSize
                        }
                        Text {
                            text: groupCard.sectionTitle.toUpperCase()
                            color: sidebar.secondaryColor
                            renderType: Text.NativeRendering
                            font.bold: true
                            font.pixelSize: dock.fontPixelSize
                            font.family: dock.fontFamily
                            elide: Text.ElideRight
                        }
                        Item { Layout.fillWidth: true; visible: dock.textAlignment !== "right" }
                    }
                    Text {
                        visible: groupCard.hardwareName.length > 0
                        text: groupCard.hardwareName
                        color: sidebar.foregroundColor
                        renderType: Text.NativeRendering
                        font.pixelSize: dock.fontPixelSize
                        font.family: dock.fontFamily
                        font.bold: true
                        wrapMode: Text.WordWrap
                        horizontalAlignment: dock.textAlignment === "right" ? Text.AlignRight : Text.AlignLeft
                        Layout.fillWidth: true
                    }

                    Repeater {
                        model: groupCard.readings.length
                        delegate: ColumnLayout {
                            id: readingBlock
                            required property int index
                            readonly property var reading: groupCard.readings[index]
                            Layout.fillWidth: true
                            spacing: 3

                            Text {
                                visible: readingBlock.reading.deviceHeader.length > 0
                                text: readingBlock.reading.deviceHeader
                                color: sidebar.foregroundColor
                                renderType: Text.NativeRendering
                                font.bold: true
                                font.pixelSize: dock.fontPixelSize
                                font.family: dock.fontFamily
                                Layout.fillWidth: true
                                horizontalAlignment: dock.textAlignment === "right" ? Text.AlignRight : Text.AlignLeft
                                elide: Text.ElideRight
                                topPadding: 3
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 7
                                Text {
                                    text: readingBlock.reading.label
                                    color: sidebar.secondaryColor
                                    renderType: Text.NativeRendering
                                    font.pixelSize: dock.fontPixelSize
                                    font.family: dock.fontFamily
                                    Layout.fillWidth: true
                                    horizontalAlignment: dock.textAlignment === "right" ? Text.AlignRight : Text.AlignLeft
                                    wrapMode: Text.WordWrap
                                }
                                Text {
                                    text: readingBlock.reading.display
                                    renderType: Text.NativeRendering
                                    color: readingBlock.reading.available
                                           ? sidebar.foregroundColor : sidebar.secondaryColor
                                    font.bold: true
                                    font.pixelSize: dock.fontPixelSize
                                    font.family: dock.fontFamily
                                    horizontalAlignment: Text.AlignRight
                                    Layout.maximumWidth: 176
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                    }

                    Canvas {
                        id: sectionGraph
                        property var seriesValues: groupCard.summaryHistory
                        readonly property int graphRevision: graphPrefs.revision
                        readonly property string strokeColor: (graphRevision >= 0)
                            ? graphPrefs.colorFor(groupCard.groupId) : "#67B7F7"
                        readonly property real strokeWidth: graphPrefs.lineThickness
                        readonly property bool showGrid: graphPrefs.gridVisible
                        visible: graphRevision >= 0 && graphPrefs.graphsVisible
                                 && graphPrefs.sectionEnabled(groupCard.groupId)
                                 && seriesValues && seriesValues.length >= 2
                        Layout.fillWidth: true
                        Layout.preferredHeight: visible ? 24 : 0
                        onSeriesValuesChanged: requestPaint()
                        onGraphRevisionChanged: requestPaint()
                        onWidthChanged: requestPaint()
                        onHeightChanged: requestPaint()
                        onPaint: {
                            const context = getContext("2d")
                            context.clearRect(0, 0, width, height)
                            const values = seriesValues
                            if (!values || values.length < 2 || width < 4 || height < 4)
                                return
                            if (showGrid) {
                                context.beginPath()
                                context.lineWidth = 0.5
                                context.strokeStyle = "#556779"
                                for (let row = 1; row <= 3; ++row) {
                                    const y = row * (height - 2) / 4
                                    context.moveTo(1, y)
                                    context.lineTo(width - 1, y)
                                }
                                context.stroke()
                            }
                            let minimum = Number(values[0]); let maximum = minimum
                            for (let j = 1; j < values.length; ++j) {
                                const value = Number(values[j])
                                minimum = Math.min(minimum, value)
                                maximum = Math.max(maximum, value)
                            }
                            const range = Math.max(1.0, maximum - minimum)
                            context.beginPath()
                            context.lineWidth = strokeWidth
                            context.strokeStyle = strokeColor
                            for (let j = 0; j < values.length; ++j) {
                                const x = 1 + j * (width - 2) / (values.length - 1)
                                const y = height - 2 - (Number(values[j]) - minimum) / range * (height - 4)
                                if (j === 0) context.moveTo(x, y)
                                else context.lineTo(x, y)
                            }
                            context.stroke()
                        }
                    }

                    // Public IPv4 is now *inside* Network, not an always-present
                    // bottom card. Turning it off causes Network to shrink/reflow.
                    ColumnLayout {
                        visible: groupCard.groupId === "network" && publicIp.enabled && monitorPrefs.publicIpVisible
                        Layout.fillWidth: true
                        spacing: 4
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: sidebar.cardBorderColor
                        }
                        Text {
                            renderType: Text.NativeRendering
                            text: "PUBLIC IPv4"
                            color: sidebar.secondaryColor
                            font.bold: true
                            font.pixelSize: Math.max(9, dock.fontPixelSize - 1)
                            font.family: dock.fontFamily
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                renderType: Text.NativeRendering
                                text: publicIp.address.length ? publicIp.address : "—"
                                color: sidebar.foregroundColor
                                font.bold: true
                                font.pixelSize: dock.fontPixelSize
                                font.family: dock.fontFamily
                                Layout.fillWidth: true
                            }
                            Button {
                                text: "Refresh"
                                enabled: !publicIp.busy && publicIp.status !== "Disabled"
                                onClicked: publicIp.refresh()
                            }
                        }
                        Text {
                            renderType: Text.NativeRendering
                            text: publicIp.status + " · api4.ipify.org"
                            color: sidebar.secondaryColor
                            font.pixelSize: Math.max(9, dock.fontPixelSize - 1)
                            font.family: dock.fontFamily
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }

    // The right-click application menu is the only entry point to Settings.
    // The old header gear button was removed; leave menu actions unchanged.
    Menu {
        id: appMenu
        modal: false
        palette.window: "#243448"
        palette.text: "#e6edf5"
        background: Rectangle {
            color: "#243448"
            radius: 6
            border.color: "#5d7994"
        }
        MenuItem {
            id: settingsMenuItem
            text: "Settings…"
            contentItem: Text {
                text: settingsMenuItem.text
                color: "#e6edf5"
                leftPadding: 8
                verticalAlignment: Text.AlignVCenter
            }
            onTriggered: {
                settingsWindow.show()
                settingsWindow.raise()
                settingsWindow.requestActivate()
            }
        }
        MenuSeparator { }
        MenuItem {
            id: quitMenuItem
            text: "Quit Sidebar Diagnostics"
            contentItem: Text {
                text: quitMenuItem.text
                color: "#e6edf5"
                leftPadding: 8
                verticalAlignment: Text.AlignVCenter
            }
            onTriggered: Qt.quit()
        }
    }

    // Right-click the sidebar surface to open the same application menu.
    // Only right-button events are accepted, so normal left-click interaction survives.
    MouseArea {
        anchors.fill: parent
        z: 10
        acceptedButtons: Qt.RightButton
        onClicked: function(mouse) {
            appMenu.x = Math.max(4, Math.min(mouse.x, sidebar.width - appMenu.implicitWidth - 4))
            appMenu.y = Math.max(4, Math.min(mouse.y, sidebar.height - appMenu.implicitHeight - 4))
            appMenu.open()
        }
    }
}
