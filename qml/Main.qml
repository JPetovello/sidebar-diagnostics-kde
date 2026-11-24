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
    title: "Sidebar Diagnostics for KDE Plasma · v" + Qt.application.version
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
    property color foregroundColor: dock.textColor
    property color secondaryColor: dock.textColor
    property color accentColor: "#67b7f7"

    MonitorSettingsWindow {
        id: settingsWindow
        // The sidebar's Wayland layer surface is temporarily hidden and
        // recreated when its monitor changes. A nested Window otherwise
        // inherits the sidebar as transientParent, so Qt/KWin hides Settings
        // along with the sidebar. Settings must remain an independent window.
        // Keep its QML ownership and right-click menu connection unchanged.
        transientParent: null
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(58, 2 * dock.fontPixelSize + 26)
            color: sidebar.headerBackgroundColor
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                anchors.topMargin: 18
                anchors.bottomMargin: 0
                spacing: 6
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        renderType: Text.NativeRendering
                        text: "Sidebar Diagnostics"
                        color: sidebar.foregroundColor
                        font.bold: true
                        font.pixelSize: dock.fontPixelSize + 3
                        minimumPixelSize: 9
                        fontSizeMode: Text.HorizontalFit
                        wrapMode: Text.NoWrap
                        font.family: dock.fontFamily
                        elide: Text.ElideNone
                        horizontalAlignment: Text.AlignHCenter
                        Layout.fillWidth: true
                    }
                    Text {
                        renderType: Text.NativeRendering
                        text: "for KDE Plasma"
                        color: sidebar.secondaryColor
                        font.pixelSize: Math.max(10, dock.fontPixelSize - 1)
                        minimumPixelSize: 9
                        fontSizeMode: Text.HorizontalFit
                        wrapMode: Text.NoWrap
                        font.family: dock.fontFamily
                        elide: Text.ElideNone
                        horizontalAlignment: Text.AlignHCenter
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
            topMargin: 6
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
                required property var summaryTimes
                required property string summaryLabel
                required property int summaryUnit
                required property var networkSeries
                readonly property string visualizationMode: graphPrefs.revision >= 0
                    ? graphPrefs.visualizationModeFor(groupId) : "standard"
                readonly property bool visualsEnabled: graphPrefs.graphsVisible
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
                        textFormat: Text.PlainText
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
                            readonly property bool rateReading: groupCard.groupId === "network"
                                && (reading.id.endsWith(".rx") || reading.id.endsWith(".tx"))
                            readonly property bool capacityBar: (groupCard.groupId === "cpu" && reading.id === "cpu.load")
                                || (groupCard.groupId === "ram" && reading.id === "memory.load")
                                || (groupCard.groupId === "gpu" && reading.id === "gpu.load")
                                || (groupCard.groupId === "disk" && (reading.id === "disk.root"
                                    || reading.id.endsWith(".usage")))
                            Layout.fillWidth: true
                            spacing: 3

                            Text {
                                visible: readingBlock.reading.deviceHeader.length > 0
                                textFormat: Text.PlainText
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
                                    textFormat: Text.PlainText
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
                                    textFormat: Text.PlainText
                                    text: readingBlock.reading.display
                                    renderType: Text.NativeRendering
                                    color: sidebar.foregroundColor
                                    font.bold: true
                                    font.pixelSize: dock.fontPixelSize
                                    font.family: dock.fontFamily
                                    horizontalAlignment: Text.AlignRight
                                    Layout.maximumWidth: 176
                                    wrapMode: Text.Wrap
                                }
                            }
                            // The approved network typography above is unchanged.
                            // Standard mode adds two compact rate bars beneath
                            // those rows. Both use the same recent-peak scale
                            // for this adapter (rather than link capacity).
                            Rectangle {
                                visible: groupCard.visualsEnabled
                                    && groupCard.visualizationMode === "standard"
                                    && readingBlock.rateReading
                                    && readingBlock.reading.available
                                    && Number(readingBlock.reading.activityScale) > 0
                                Layout.fillWidth: true
                                Layout.preferredHeight: visible ? 7 : 0
                                radius: 3
                                color: "#293a4d"
                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: Number(readingBlock.reading.activityScale) > 0
                                        && readingBlock.reading.available
                                        ? parent.width * Math.max(0, Math.min(1,
                                            Number(readingBlock.reading.value) /
                                            Number(readingBlock.reading.activityScale))) : 0
                                    radius: parent.radius
                                    color: readingBlock.reading.id.endsWith(".rx")
                                        ? graphPrefs.colorFor("network") : "#35bda7"
                                }
                            }
                            Text {
                                visible: groupCard.visualsEnabled
                                    && groupCard.visualizationMode === "standard"
                                    && readingBlock.rateReading
                                    && !!readingBlock.reading.activityScaleDisplay
                                Layout.fillWidth: true
                                text: "Activity scale: " + readingBlock.reading.activityScaleDisplay
                                renderType: Text.NativeRendering
                                color: sidebar.secondaryColor
                                font.pixelSize: Math.max(10, dock.fontPixelSize - 2)
                                font.family: dock.fontFamily
                                horizontalAlignment: dock.textAlignment === "right"
                                    ? Text.AlignRight : Text.AlignLeft
                            }
                            // The public default is a capacity/utilization bar,
                            // not a history line. The bar is never shown for
                            // temperatures, fan RPM, clocks or I/O throughput.
                            Rectangle {
                                visible: groupCard.visualsEnabled
                                    && groupCard.visualizationMode === "standard"
                                    && readingBlock.capacityBar && readingBlock.reading.available
                                    && readingBlock.reading.value !== undefined
                                    && readingBlock.reading.value !== null
                                Layout.fillWidth: true
                                Layout.preferredHeight: visible ? 9 : 0
                                radius: 4
                                color: "#293a4d"
                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: parent.width * Math.max(0, Math.min(1,
                                        Number(readingBlock.reading.value) / 100))
                                    radius: parent.radius
                                    color: graphPrefs.colorFor(groupCard.groupId)
                                }
                            }
                        }
                    }

                    // Match the other Network readings: one label/value row,
                    // immediately after the adapter metrics and before the graph.
                    // Never render a separate public-IP card or its former footer.
                    RowLayout {
                        visible: groupCard.groupId === "network"
                                 && publicIp.enabled && monitorPrefs.publicIpVisible
                        Layout.fillWidth: true
                        spacing: 7
                        Text {
                            text: "Public IPv4"
                            color: sidebar.secondaryColor
                            renderType: Text.NativeRendering
                            font.pixelSize: dock.fontPixelSize
                            font.family: dock.fontFamily
                            Layout.fillWidth: true
                            horizontalAlignment: dock.textAlignment === "right" ? Text.AlignRight : Text.AlignLeft
                            wrapMode: Text.WordWrap
                        }
                        Text {
                            text: publicIp.busy ? "Checking…"
                                  : publicIp.status === "Current" ? publicIp.address
                                  : publicIp.address.length > 0 ? publicIp.address + " (stale)"
                                  : "Unavailable"
                            renderType: Text.NativeRendering
                            color: sidebar.foregroundColor
                            font.bold: true
                            font.pixelSize: dock.fontPixelSize
                            font.family: dock.fontFamily
                            horizontalAlignment: Text.AlignRight
                            Layout.maximumWidth: 176
                            wrapMode: Text.Wrap
                        }
                    }

                    Text {
                        visible: groupCard.visualsEnabled && groupCard.visualizationMode === "line"
                            && (groupCard.groupId === "network"
                                ? groupCard.networkSeries && groupCard.networkSeries.length > 0
                                : groupCard.summaryHistory && groupCard.summaryHistory.length >= 2)
                        Layout.fillWidth: true
                        text: groupCard.summaryLabel
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        color: sidebar.secondaryColor
                        renderType: Text.NativeRendering
                        font.pixelSize: Math.max(10, dock.fontPixelSize - 2)
                    }
                    // Legend is shown for dual-series network history only.
                    RowLayout {
                        visible: groupCard.visualsEnabled
                            && groupCard.visualizationMode === "line"
                            && groupCard.groupId === "network"
                            && groupCard.networkSeries && groupCard.networkSeries.length > 0
                        Layout.fillWidth: true
                        spacing: 12
                        Repeater {
                            model: groupCard.groupId === "network" ? groupCard.networkSeries : []
                            delegate: RowLayout {
                                required property var modelData
                                spacing: 4
                                Rectangle {
                                    Layout.preferredWidth: 12
                                    Layout.preferredHeight: 3
                                    color: modelData.direction === "Download"
                                        ? graphPrefs.colorFor("network") : "#35bda7"
                                }
                                Text {
                                    text: modelData.direction
                                    color: sidebar.secondaryColor
                                    renderType: Text.NativeRendering
                                    font.pixelSize: Math.max(10, dock.fontPixelSize - 2)
                                    font.family: dock.fontFamily
                                }
                            }
                        }
                        Item { Layout.fillWidth: true }
                    }
                    Canvas {
                        id: sectionGraph
                        property var seriesValues: groupCard.summaryHistory
                        property var seriesTimes: groupCard.summaryTimes
                        property int seriesUnit: groupCard.summaryUnit
                        property var networkLines: groupCard.networkSeries
                        readonly property int graphRevision: graphPrefs.revision
                        readonly property string strokeColor: (graphRevision >= 0)
                            ? graphPrefs.colorFor(groupCard.groupId) : "#67B7F7"
                        readonly property real strokeWidth: graphPrefs.lineThickness
                        readonly property bool showGrid: graphPrefs.gridVisible
                        visible: graphRevision >= 0 && groupCard.visualsEnabled
                                 && groupCard.visualizationMode === "line"
                                 && (groupCard.groupId === "network"
                                     ? networkLines && networkLines.length > 0
                                     : seriesValues && seriesValues.length >= 2)
                        Layout.fillWidth: true
                        Layout.preferredHeight: visible ? (groupCard.groupId === "network" ? 36 : 24) : 0
                        onSeriesValuesChanged: requestPaint()
                        onSeriesTimesChanged: requestPaint()
                        onSeriesUnitChanged: requestPaint()
                        onNetworkLinesChanged: requestPaint()
                        onGraphRevisionChanged: requestPaint()
                        onWidthChanged: requestPaint()
                        onHeightChanged: requestPaint()
                        onPaint: {
                            const context = getContext("2d")
                            context.clearRect(0, 0, width, height)
                            const network = groupCard.groupId === "network"
                            const lines = network ? networkLines : [{ values: seriesValues, times: seriesTimes }]
                            if (!lines || lines.length === 0 || width < 4 || height < 4)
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
                            let minimum = Infinity
                            let maximum = -Infinity
                            let firstTime = Infinity
                            let lastTime = -Infinity
                            for (let i = 0; i < lines.length; ++i) {
                                const values = lines[i].values
                                if (!values) continue
                                for (let j = 0; j < values.length; ++j) {
                                    const value = Number(values[j])
                                    if (!Number.isFinite(value)) continue
                                    minimum = Math.min(minimum, value)
                                    maximum = Math.max(maximum, value)
                                }
                                const times = lines[i].times
                                if (times && times.length === values.length) {
                                    firstTime = Math.min(firstTime, Number(times[0]))
                                    lastTime = Math.max(lastTime, Number(times[times.length - 1]))
                                }
                            }
                            if (!Number.isFinite(minimum) || !Number.isFinite(maximum)) return
                            // Shared axes: throughput starts at zero, percentage
                            // keeps its stable 0..100 scale. Both network traces
                            // use the same MB/s axis and monotonic time axis.
                            // GroupedSensorsModel::SummaryUnit (not display text).
                            const percent = seriesUnit === 1
                            const rate = network || seriesUnit === 3
                            if (percent || rate) minimum = 0
                            if (percent) maximum = 100
                            // For near-idle network activity, don't squash a
                            // few KB/s into a line calibrated for 1 MB/s.
                            const range = Math.max(network ? 0.016 : 1.0, maximum - minimum)
                            const useTimes = Number.isFinite(firstTime)
                                && Number.isFinite(lastTime) && lastTime > firstTime
                            for (let i = 0; i < lines.length; ++i) {
                                const values = lines[i].values
                                if (!values || values.length < 2) continue
                                const times = lines[i].times
                                const timed = useTimes && times && times.length === values.length
                                context.beginPath()
                                context.lineWidth = strokeWidth
                                context.strokeStyle = network && lines[i].direction === "Upload"
                                    ? "#35bda7" : strokeColor
                                let started = false
                                for (let j = 0; j < values.length; ++j) {
                                    const value = Number(values[j])
                                    if (!Number.isFinite(value)) { started = false; continue }
                                    const x = timed
                                        ? 1 + (Number(times[j]) - firstTime) / (lastTime - firstTime) * (width - 2)
                                        : 1 + j * (width - 2) / (values.length - 1)
                                    const y = height - 2 - (value - minimum) / range * (height - 4)
                                    if (!started) { context.moveTo(x, y); started = true }
                                    else context.lineTo(x, y)
                                }
                                context.stroke()
                            }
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
