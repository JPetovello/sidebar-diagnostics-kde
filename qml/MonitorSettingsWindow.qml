import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

ApplicationWindow {
    id: settingsWindow
    visible: false
    // QML Window.screen exposes width/height, NOT the C++ QScreen::availableGeometry.
    // Its screen may initially be null or report zero size on Wayland; use a safe
    // provisional fallback until the compositor provides real dimensions.
    readonly property int usableScreenWidth: (settingsWindow.screen && settingsWindow.screen.width >= 640)
                                            ? settingsWindow.screen.width : 1280
    readonly property int usableScreenHeight: (settingsWindow.screen && settingsWindow.screen.height >= 560)
                                             ? settingsWindow.screen.height : 1440
    // Appearance is the tallest page. On a normal monitor, Settings should
    // open roomy and not shrink below its Appearance page's practical size.
    readonly property int appearanceMinimumHeight: Math.max(1160, Math.ceil(appearanceContent.implicitHeight) + 180)
    readonly property int screenWidthLimit: Math.max(480, usableScreenWidth - 48)
    readonly property int screenHeightLimit: Math.max(480, usableScreenHeight - 48)
    minimumWidth: Math.min(960, screenWidthLimit)
    minimumHeight: Math.min(appearanceMinimumHeight, screenHeightLimit)
    width: Math.max(minimumWidth, Math.min(dock.settingsWindowWidth, screenWidthLimit))
    height: Math.max(minimumHeight, Math.min(dock.settingsWindowHeight, screenHeightLimit))

    // Do not persist initial window-manager geometry during creation/showing.
    // Only begin tracking after Qt has restored the saved, screen-clamped size.
    property bool geometryTrackingReady: false
    function restoreSavedGeometry() {
        if (!visible) return
        const desiredWidth = Math.max(minimumWidth, Math.min(dock.settingsWindowWidth, screenWidthLimit))
        const desiredHeight = Math.max(minimumHeight, Math.min(dock.settingsWindowHeight, screenHeightLimit))
        if (width !== desiredWidth) width = desiredWidth
        if (height !== desiredHeight) height = desiredHeight
        geometryTrackingReady = true
    }
    onUsableScreenWidthChanged: {
        if (visible) {
            geometryTrackingReady = false
            Qt.callLater(settingsWindow.restoreSavedGeometry)
        }
    }
    onUsableScreenHeightChanged: {
        if (visible) {
            geometryTrackingReady = false
            Qt.callLater(settingsWindow.restoreSavedGeometry)
        }
    }
    // Debounce actual user resizing; also save when closed.
    onWidthChanged: { if (visible && geometryTrackingReady) geometrySaveTimer.restart() }
    onHeightChanged: { if (visible && geometryTrackingReady) geometrySaveTimer.restart() }
    onClosing: {
        geometrySaveTimer.stop()
        if (geometryTrackingReady)
            dock.saveSettingsWindowSize(Math.round(width), Math.round(height))
        geometryTrackingReady = false
    }
    Timer {
        id: geometrySaveTimer
        interval: 400
        repeat: false
        onTriggered: {
            if (settingsWindow.visible && settingsWindow.geometryTrackingReady)
                dock.saveSettingsWindowSize(Math.round(settingsWindow.width), Math.round(settingsWindow.height))
        }
    }
    title: "Sidebar Diagnostics for KDE Plasma — Settings"
    color: "#111923"
    palette.window: "#111923"
    palette.windowText: "#e6edf5"
    palette.button: "#26374b"
    palette.buttonText: "#e6edf5"
    palette.base: "#182331"
    palette.text: "#e6edf5"
    palette.highlight: "#67b7f7"
    property color textColor: "#e6edf5"
    property color subtleColor: "#a8bbcf"
    property bool originalProjectLinkFailed: false
    property bool releasesLinkFailed: false
    property string widthError: ""
    property string fontSizeError: ""
    property string textColorError: ""
    property string alertColorError: ""
    property string graphColorError: ""
    property var installedFontFamilies: []
    property var matchingFontFamilies: []

    function filterFontFamilies(text) {
        const needle = text.trim().toLocaleLowerCase()
        matchingFontFamilies = needle.length === 0
            ? installedFontFamilies
            : installedFontFamilies.filter(function(family) {
                  return family.toLocaleLowerCase().indexOf(needle) !== -1
              })
    }
    function openFontChooser() {
        // Loaded on demand: no all-fonts dropdown or huge dialog at startup.
        if (installedFontFamilies.length === 0)
            installedFontFamilies = Qt.fontFamilies()
        fontChooser.pendingFamily = dock.fontFamily
        fontSearch.text = ""
        filterFontFamilies("")
        fontChooser.open()
    }

    function applyFontSize() {
        const raw = fontSizeField.text.trim()
        const parsed = Number(raw)
        if (!/^\d+$/.test(raw) || !Number.isInteger(parsed) || parsed < 8 || parsed > 26) {
            fontSizeError = "Enter an integer from 8 to 26 pixels."
            return
        }
        dock.fontPixelSize = parsed
        fontSizeError = ""
        fontSizeField.focus = false
    }
    function applyTextColor() {
        if (!/^#[a-fA-F0-9]{6}$/.test(textColorField.text.trim())) {
            textColorError = "Enter a colour like #E6EDF5."
            return
        }
        dock.textColor = textColorField.text.trim()
        textColorError = ""
        textColorField.focus = false
    }
    function applyAlertColor() {
        if (!/^#[a-fA-F0-9]{6}$/.test(alertColorField.text.trim())) {
            alertColorError = "Enter a colour like #FF4136."
            return
        }
        dock.alertTextColor = alertColorField.text.trim()
        alertColorError = ""
        alertColorField.focus = false
    }

    function applyGraphGlobalColor() {
        const value = graphGlobalColorField.text.trim()
        if (!/^#[a-fA-F0-9]{6}$/.test(value)) {
            graphColorError = "Enter a colour like #67B7F7."
            return
        }
        graphPrefs.globalColor = value
        graphColorError = ""
        graphGlobalColorField.focus = false
    }

    Popup {
        id: fontChooser
        parent: Overlay.overlay
        property string pendingFamily: ""
        x: Math.max(12, Math.round((parent.width - width) / 2))
        y: Math.max(12, Math.round((parent.height - height) / 2))
        width: Math.min(520, settingsWindow.width - 48)
        height: Math.min(480, settingsWindow.height - 70)
        padding: 14
        modal: true
        dim: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            color: "#14202e"
            radius: 8
            border.color: "#4b6880"
        }
        onOpened: {
            fontSearch.forceActiveFocus()
            const selectedIndex = settingsWindow.matchingFontFamilies.indexOf(pendingFamily)
            if (selectedIndex >= 0)
                fontResults.positionViewAtIndex(selectedIndex, ListView.Center)
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 9
            Label {
                text: "Choose sidebar font"
                color: settingsWindow.textColor
                font.pixelSize: 17
                font.bold: true
            }
            Label {
                text: "Search any installed font. Size is set separately in Appearance."
                color: settingsWindow.subtleColor
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            TextField {
                id: fontSearch
                Layout.fillWidth: true
                placeholderText: "Search fonts (e.g. Ubuntu, Noto, DejaVu)"
                selectByMouse: true
                onTextChanged: settingsWindow.filterFontFamilies(text)
                onAccepted: {
                    if (settingsWindow.matchingFontFamilies.length === 1) {
                        dock.fontFamily = settingsWindow.matchingFontFamilies[0]
                        fontChooser.close()
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: settingsWindow.matchingFontFamilies.length + " matching fonts"
                    color: settingsWindow.subtleColor
                    font.pixelSize: 12
                }
                Item { Layout.fillWidth: true }
                Label {
                    textFormat: Text.PlainText; text: "Current: " + dock.fontFamily
                    color: settingsWindow.subtleColor
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.maximumWidth: 245
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#182331"
                radius: 5
                border.color: "#405469"
                ListView {
                    id: fontResults
                    anchors.fill: parent
                    anchors.margins: 3
                    clip: true
                    model: settingsWindow.matchingFontFamilies
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                    delegate: ItemDelegate {
                        id: fontRow
                        required property string modelData
                        width: fontResults.width
                        height: 32
                        text: modelData
                        highlighted: fontChooser.pendingFamily === modelData
                        onClicked: fontChooser.pendingFamily = modelData
                        contentItem: Text {
                            textFormat: Text.PlainText; text: fontRow.text
                            color: "#e6edf5"
                            font.pixelSize: 13
                            elide: Text.ElideRight
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            radius: 3
                            color: fontRow.highlighted ? "#315875"
                                : fontRow.hovered ? "#283b50" : "transparent"
                        }
                    }
                }
                Label {
                    anchors.centerIn: parent
                    visible: settingsWindow.matchingFontFamilies.length === 0
                    text: "No matching installed fonts"
                    color: settingsWindow.subtleColor
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 52
                color: "#203144"
                radius: 5
                border.color: "#405469"
                Text {
                    anchors.fill: parent
                    anchors.margins: 9
                    text: "The quick brown fox jumps over the lazy dog"
                    color: dock.textColor
                    font.family: fontChooser.pendingFamily.length > 0
                                 ? fontChooser.pendingFamily : dock.fontFamily
                    font.pixelSize: dock.fontPixelSize
                    renderType: Text.NativeRendering
                    elide: Text.ElideRight
                    verticalAlignment: Text.AlignVCenter
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                DarkButton { text: "Cancel"; onClicked: fontChooser.close() }
                DarkButton {
                    text: "Use font"
                    enabled: fontChooser.pendingFamily.length > 0
                    onClicked: {
                        dock.fontFamily = fontChooser.pendingFamily
                        fontChooser.close()
                    }
                }
            }
        }
    }
    ColorDialog {
        id: normalColorPicker
        title: "Choose sidebar text colour"
        onAccepted: dock.textColor = selectedColor.toString()
    }
    ColorDialog {
        id: alertColorPicker
        title: "Choose sidebar alert colour"
        onAccepted: dock.alertTextColor = selectedColor.toString()
    }
    ColorDialog {
        id: graphColorPicker
        property string groupId: ""
        title: groupId.length ? "Choose section graph colour" : "Choose default graph colour"
        onAccepted: {
            if (groupId.length > 0)
                graphPrefs.setSectionColor(groupId, selectedColor.toString())
            else
                graphPrefs.globalColor = selectedColor.toString()
        }
    }
    Connections {
        target: graphPrefs
        function onChanged() {
            if (!graphGlobalColorField.activeFocus)
                graphGlobalColorField.text = graphPrefs.globalColor
        }
    }
    Connections {
        target: dock
        function onFontPixelSizeChanged() { if (!fontSizeField.activeFocus) fontSizeField.text = String(dock.fontPixelSize) }
        function onTextColorChanged() { if (!textColorField.activeFocus) textColorField.text = dock.textColor }
        function onAlertTextColorChanged() { if (!alertColorField.activeFocus) alertColorField.text = dock.alertTextColor }
    }

    function refreshCustomNames() {
        cpuNameField.text = monitorPrefs.customHardwareName("CPU", sensorsModel.cpuHardwareId)
        gpuNameField.text = monitorPrefs.customHardwareName("GPU", sensorsModel.gpuHardwareId)
    }
    Connections {
        target: sensorsModel
        function onHardwareNamesChanged() {
            if (!gpuNameField.activeFocus)
                gpuNameField.text = monitorPrefs.customHardwareName("GPU", sensorsModel.gpuHardwareId)
        }
    }

    // Some Qt Quick desktop styles ignore palette.text for CheckBox labels.
    // Force readable light labels without changing the KDE application theme.
    component ReadableCheckBox: CheckBox {
        id: readableCheck
        contentItem: Text {
            textFormat: Text.PlainText; text: readableCheck.text
            font: readableCheck.font
            color: readableCheck.enabled ? "#e6edf5" : "#a8bbcf"
            verticalAlignment: Text.AlignVCenter
            leftPadding: readableCheck.indicator.width + readableCheck.spacing
            wrapMode: Text.Wrap
            opacity: readableCheck.enabled ? 1.0 : 0.75
        }
    }

    // Consistent dark Buttons in development and installed builds, independent
    // of the Qt Quick Controls platform style. No global KDE theme changes.
    component DarkButton: Button {
        id: darkButton
        leftPadding: 10
        rightPadding: 10
        topPadding: 6
        bottomPadding: 6
        contentItem: Text {
            text: darkButton.text
            font: darkButton.font
            color: darkButton.enabled ? "#e6edf5" : "#8fa3b5"
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            implicitWidth: 80
            implicitHeight: 32
            radius: 4
            border.color: "#35475a"
            color: !darkButton.enabled ? "#1b2837"
                    : darkButton.down ? "#36536c"
                    : darkButton.hovered ? "#30455b" : "#26374b"
        }
    }

    component ReadableTabButton: TabButton {
        id: readableTab
        property string iconName: ""
        // Keep the entire icon + title inside its tab. Qt's default equal-width
        // distribution clips longer names such as Appearance on a 960px window.
        // A measured minimum also works with larger icon sizes and font scaling.
        TextMetrics {
            id: tabLabelMetrics
            text: readableTab.text
            font.pixelSize: 13
            font.bold: true  // reserve space for selected/emboldened labels
        }
        readonly property real naturalTabWidth: Math.max(
            76,
            Math.ceil(tabLabelMetrics.advanceWidth)
              + Math.min(dock.sectionIconSize, iconName === "about" ? 22 : 24)
              + 5 + 22)  // icon/text gap and breathing room on both sides
        width: naturalTabWidth + settingsTabs.extraWidthPerTab
        contentItem: RowLayout {
            spacing: 5
            Item { Layout.fillWidth: true }
            AboutIcon {
                visible: readableTab.iconName === "about"
                pixelSize: Math.min(dock.sectionIconSize, 22)
                Layout.preferredWidth: visible ? pixelSize : 0
                Layout.preferredHeight: visible ? pixelSize : 0
            }
            SectionIcon {
                visible: readableTab.iconName.length > 0 && readableTab.iconName !== "about"
                iconName: readableTab.iconName === "about" ? "cpu" : (readableTab.iconName || "cpu")
                pixelSize: Math.min(dock.sectionIconSize, 24)
                Layout.preferredWidth: visible ? pixelSize : 0
                Layout.preferredHeight: visible ? pixelSize : 0
            }
            Text {
                text: readableTab.text
                color: "#e6edf5"
                font.pixelSize: 13
                font.bold: readableTab.checked
                verticalAlignment: Text.AlignVCenter
            }
            Item { Layout.fillWidth: true }
        }
        background: Rectangle {
            // No bright default tab borders. Selection uses a dark-blue fill
            // with a small accent underline, matching the rest of Settings.
            color: readableTab.checked ? "#314b64" : "#1d2b3c"
            radius: 4
            border.width: 0
            Rectangle {
                visible: readableTab.checked
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 2
                radius: 1
                color: "#67b7f7"
            }
        }
    }

    // Each hardware page shows just that family's dynamically discovered readings.
    // The filtered models omit unrelated metrics before creating delegates.
    component MetricChoices: ColumnLayout {
        id: metricChoices
        property var metricModel
        spacing: 3
        Repeater {
            model: metricChoices.metricModel
            delegate: Item {
                required property string sensorId
                required property string label
                Layout.fillWidth: true
                Layout.preferredHeight: metricOption.implicitHeight + 4
                ReadableCheckBox {
                    id: metricOption
                    anchors.left: parent.left
                    anchors.right: parent.right
                    text: parent.label
                    checked: (monitorPrefs.revision >= 0) && monitorPrefs.metricEnabled(parent.sensorId)
                    onClicked: monitorPrefs.setMetricEnabled(parent.sensorId, checked)
                }
            }
        }
    }

    function applyWidth() {
        const raw = widthField.text.trim()
        const number = Number(raw)
        if (!/^\d+$/.test(raw) || !Number.isInteger(number) || number < 220 || number > 600) {
            widthError = "Enter a whole number from 220 to 600."
            return
        }
        dock.panelWidth = number
        widthField.text = String(dock.panelWidth)
        widthError = ""
        widthField.focus = false
    }

    onVisibleChanged: {
        if (visible) {
            autostart.refresh()
            geometryTrackingReady = false
            geometrySaveTimer.stop()
            // Restore only after the actual target screen has been assigned.
            Qt.callLater(settingsWindow.restoreSavedGeometry)
            refreshCustomNames()
            widthField.text = String(dock.panelWidth)
            widthError = ""
            fontSizeField.text = String(dock.fontPixelSize)
            textColorField.text = dock.textColor
            alertColorField.text = dock.alertTextColor
            fontSizeError = ""
            textColorError = ""
            alertColorError = ""
            graphColorError = ""
            graphGlobalColorField.text = graphPrefs.globalColor
        } else {
            geometryTrackingReady = false
            geometrySaveTimer.stop()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 10

        Label {
            text: "SETTINGS"
            color: settingsWindow.textColor
            font.bold: true
            font.pixelSize: 19
            Layout.fillWidth: true
        }
        Label {
            readonly property bool saveError: dock.settingsError || monitorPrefs.settingsError || graphPrefs.settingsError
            text: saveError
                ? "A settings read or save failed during this session. Changes may not survive restart. Check configuration directory permissions and free space."
                : "Hardware-specific monitoring, docking, and appearance. Changes save immediately."
            color: saveError ? "#ffb86c" : settingsWindow.subtleColor
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        TabBar {
            id: settingsTabs
            Layout.fillWidth: true
            spacing: 3
            padding: 0
            // Use content-aware tab widths. Share remaining room equally so
            // all nine tabs fill the bar at normal window sizes. When the
            // window is narrower, Qt TabBar's built-in flicking handles overflow.
            readonly property real naturalTabsWidth: {
                let sum = 0
                for (let i = 0; i < count; ++i) {
                    const tab = itemAt(i)
                    if (tab) sum += tab.naturalTabWidth
                }
                return sum
            }
            readonly property real extraWidthPerTab: count > 0
                ? Math.max(0, width - naturalTabsWidth - (count - 1) * spacing) / count
                : 0
            background: Rectangle { color: "#111923" }
            ReadableTabButton { text: "About"; iconName: "about" }
            ReadableTabButton { text: "CPU"; iconName: "cpu" }
            ReadableTabButton { text: "RAM"; iconName: "ram" }
            ReadableTabButton { text: "GPU"; iconName: "gpu" }
            ReadableTabButton { text: "Drives"; iconName: "disk" }
            ReadableTabButton { text: "Network"; iconName: "network" }
            ReadableTabButton { text: "Graphs"; iconName: "graphs" }
            ReadableTabButton { text: "Docking"; iconName: "docking" }
            ReadableTabButton { text: "Appearance"; iconName: "appearance" }
        }
        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: settingsTabs.currentIndex

            ScrollView {
                id: aboutScroll
                clip: true
                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                contentWidth: availableWidth
                ColumnLayout {
                    width: aboutScroll.availableWidth
                    spacing: 14

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: aboutHeading.implicitHeight + 42
                        radius: 7
                        color: "#1d2b3c"
                        border.color: "#334658"
                        RowLayout {
                            id: aboutHeading
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 20
                            spacing: 17
                            AboutIcon {
                                pixelSize: 60
                                Layout.preferredWidth: 60
                                Layout.preferredHeight: 60
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                Label {
                                    text: "Sidebar Diagnostics for KDE Plasma"
                                    color: settingsWindow.textColor
                                    font.pixelSize: 21
                                    font.bold: true
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                                Label {
                                    text: "Version " + Qt.application.version
                                    color: settingsWindow.subtleColor
                                    font.pixelSize: 14
                                }
                                Label {
                                    text: "Native KDE Plasma 6 / Wayland hardware-monitoring sidebar"
                                    color: settingsWindow.subtleColor
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: updateDetails.implicitHeight + 32
                        radius: 7
                        color: "#1d2b3c"
                        border.color: "#334658"
                        ColumnLayout {
                            id: updateDetails
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 16
                            spacing: 10
                            Label {
                                text: "UPDATES AND DOWNLOADS"
                                font.bold: true
                                color: settingsWindow.textColor
                            }
                            Label {
                                text: "Release downloads: DEB and source archives on GitHub Releases."
                                color: settingsWindow.subtleColor
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                DarkButton {
                                    text: updateChecker.checking ? "Checking…" : "Check for Updates"
                                    enabled: !updateChecker.checking
                                    onClicked: updateChecker.checkNow()
                                }
                                DarkButton {
                                    text: "GitHub Releases"
                                    onClicked: settingsWindow.releasesLinkFailed = !externalLinks.openReleases()
                                }
                            }
                            Label {
                                visible: settingsWindow.releasesLinkFailed
                                text: "Browser launch failed. Open: https://github.com/JPetovello/sidebar-diagnostics-kde/releases"
                                color: "#ffb7a8"
                                wrapMode: Text.WrapAnywhere
                                Layout.fillWidth: true
                            }
                            Label {
                                text: updateChecker.statusText
                                color: updateChecker.updateAvailable ? "#9fd4ac" : settingsWindow.subtleColor
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            Label {
                                text: "Checks public GitHub releases only. Private releases are not accessible to this check. No automatic checking, downloads or installation."
                                color: settingsWindow.subtleColor
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                    }
                    Label {
                        text: "ABOUT THIS APPLICATION"
                        color: settingsWindow.textColor
                        font.bold: true
                    }
                    Label {
                        text: "Monitor CPU, GPU, memory, mounted drives and network activity in a configurable sidebar. Adjust sensors, graphs, docking and appearance using the tabs above."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: originalProjectDetails.implicitHeight + 32
                        radius: 7
                        color: "#1d2b3c"
                        border.color: "#334658"
                        ColumnLayout {
                            id: originalProjectDetails
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 16
                            spacing: 10
                            Label {
                                text: "ORIGINAL PROJECT CREDIT"
                                font.bold: true
                                color: settingsWindow.textColor
                            }
                            Label {
                                text: "Inspired by Sidebar Diagnostics for Windows, created by ArcadeRenegade."
                                color: settingsWindow.subtleColor
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            DarkButton {
                                text: "ArcadeRenegade on GitHub"
                                onClicked: settingsWindow.originalProjectLinkFailed = !externalLinks.openOriginalProject()
                            }
                            TextField {
                                visible: settingsWindow.originalProjectLinkFailed
                                text: "https://github.com/ArcadeRenegade/SidebarDiagnostics"
                                readOnly: true
                                selectByMouse: true
                                Layout.fillWidth: true
                                ToolTip.visible: hovered
                                ToolTip.text: "Could not launch your browser. Select and copy this URL."
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: licenseDetails.implicitHeight + 32
                        radius: 7
                        color: "#1d2b3c"
                        border.color: "#334658"
                        ColumnLayout {
                            id: licenseDetails
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 16
                            spacing: 8
                            Label { text: "LICENCE"; font.bold: true; color: settingsWindow.textColor }
                            Label {
                                text: "GNU General Public License version 3 or later (GPL-3.0-or-later)."
                                color: settingsWindow.subtleColor
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            Label {
                                text: "Full licence and copyright notices are included with the installed application and source archive."
                                color: settingsWindow.subtleColor
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: aboutDetails.implicitHeight + 32
                        radius: 7
                        color: "#1d2b3c"
                        border.color: "#334658"
                        ColumnLayout {
                            id: aboutDetails
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 16
                            spacing: 10
                            Label { text: "PRIVACY AND CONFIGURATION"; font.bold: true; color: settingsWindow.textColor }
                            Label {
                                text: "Sensor monitoring is local and read-only. Settings are stored locally; graph history stays in memory. No telemetry or automatic updates. The optional public IPv4 lookup may contact api4.ipify.org if enabled."
                                color: settingsWindow.subtleColor
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.topMargin: 5
                        implicitHeight: 1
                        color: "#334658"
                    }
                    ReadableCheckBox {
                        text: "Start automatically at login"
                        Layout.fillWidth: true
                        enabled: autostart.known
                        checkState: !autostart.known ? Qt.PartiallyChecked
                                    : autostart.enabled ? Qt.Checked : Qt.Unchecked
                        // Keep the check mark bound to the actual on-disk state.
                        nextCheckState: function() { return checkState }
                        onClicked: autostart.setEnabled(!autostart.enabled)
                    }
                    Label {
                        text: "Automatically launch Sidebar Diagnostics when you sign in to KDE Plasma."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Label {
                        visible: autostart.error.length > 0
                        text: autostart.error
                        textFormat: Text.PlainText
                        color: "#ffb86c"
                        wrapMode: Text.WrapAnywhere
                        Layout.fillWidth: true
                    }
                }
            }

            ScrollView {
                id: cpuScroll
                clip: true
                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                contentWidth: availableWidth
                ColumnLayout {
                    width: cpuScroll.availableWidth
                    spacing: 9
                    Label { text: "CPU MONITORING"; color: settingsWindow.textColor; font.bold: true }
                    ReadableCheckBox {
                        text: "Show CPU section"
                        checked: (monitorPrefs.revision >= 0) && monitorPrefs.categoryEnabled("CPU")
                        onClicked: monitorPrefs.setCategoryEnabled("CPU", checked)
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: cpuHardwareLayout.implicitHeight + 18
                        radius: 6
                        color: "#1d2b3c"; border.color: "#334658"
                        ColumnLayout {
                            id: cpuHardwareLayout
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 9
                            spacing: 7
                            Label {
                                textFormat: Text.PlainText; text: sensorsModel.cpuModelName
                                color: settingsWindow.textColor
                                font.pixelSize: 15
                                font.bold: true
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                rowSpacing: 8
                                columnSpacing: 18
                                Label { textFormat: Text.PlainText; text: "Manufacturer: " + sensorsModel.cpuVendor; color: settingsWindow.subtleColor }
                                Label { textFormat: Text.PlainText; text: "Architecture: " + sensorsModel.cpuArchitecture; color: settingsWindow.subtleColor }
                                Label {
                                    text: "Physical cores: " + (sensorsModel.cpuPhysicalCores > 0
                                           ? sensorsModel.cpuPhysicalCores : "Not reported")
                                    color: settingsWindow.subtleColor
                                }
                                Label { text: "Logical processors: " + sensorsModel.cpuLogicalProcessors; color: settingsWindow.subtleColor }
                                Label { text: "Threads per core: " + sensorsModel.cpuThreadsPerCore; color: settingsWindow.subtleColor }
                                Label {
                                    text: "CPU packages: " + (sensorsModel.cpuPackages > 0
                                          ? sensorsModel.cpuPackages : "Not reported")
                                    color: settingsWindow.subtleColor
                                }
                            }
                        }
                    }
                    Label { text: "CUSTOM CPU DISPLAY NAME"; color: settingsWindow.textColor; font.bold: true }
                    Label {
                        text: "Optional label for this detected processor. Does not change its identity or sensors."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap; Layout.fillWidth: true
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        TextField {
                            id: cpuNameField
                            Layout.fillWidth: true
                            maximumLength: 96
                            placeholderText: "Use detected CPU name"
                            onAccepted: monitorPrefs.setCustomHardwareName("CPU", sensorsModel.cpuHardwareId, text)
                        }
                        DarkButton {
                            text: "Apply"
                            onClicked: monitorPrefs.setCustomHardwareName("CPU", sensorsModel.cpuHardwareId, cpuNameField.text)
                        }
                        DarkButton {
                            text: "Reset"
                            onClicked: {
                                monitorPrefs.setCustomHardwareName("CPU", sensorsModel.cpuHardwareId, "")
                                cpuNameField.text = ""
                            }
                        }
                    }
                    Label { text: "CPU READINGS"; color: settingsWindow.textColor; font.bold: true }
                    MetricChoices { metricModel: cpuMetrics; Layout.fillWidth: true }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: "#405469" }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: "INDIVIDUAL LOGICAL PROCESSORS"; color: settingsWindow.textColor; font.bold: true }
                        Item { Layout.fillWidth: true }
                        DarkButton {
                            text: "Enable all"
                            onClicked: monitorPrefs.setCpuCoreMetricsEnabled(sensorsModel.cpuLogicalProcessorIds, true)
                        }
                        DarkButton {
                            text: "Disable all"
                            onClicked: monitorPrefs.setCpuCoreMetricsEnabled(sensorsModel.cpuLogicalProcessorIds, false)
                        }
                    }
                    Label {
                        text: "Linux reports " + sensorsModel.cpuLogicalProcessors + " online logical processors. These are threads, not necessarily physical cores. Individual utilization is off by default."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: 4
                        rowSpacing: 2
                        columnSpacing: 8
                        Repeater {
                            model: sensorsModel.cpuLogicalProcessorIds
                            delegate: ReadableCheckBox {
                                required property string modelData
                                readonly property string cpuSensorId: "cpu.core." + modelData
                                text: "Logical CPU " + modelData
                                checked: (monitorPrefs.revision >= 0) && monitorPrefs.metricEnabled(cpuSensorId)
                                onClicked: monitorPrefs.setMetricEnabled(cpuSensorId, checked)
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }

            ScrollView {
                id: ramScroll
                clip: true
                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                contentWidth: availableWidth
                ColumnLayout {
                    width: ramScroll.availableWidth
                    spacing: 10
                    Label { text: "MEMORY MONITORING"; color: settingsWindow.textColor; font.bold: true }
                    ReadableCheckBox {
                        text: "Show RAM section"
                        checked: (monitorPrefs.revision >= 0) && monitorPrefs.categoryEnabled("RAM")
                        onClicked: monitorPrefs.setCategoryEnabled("RAM", checked)
                    }
                    Label { text: "System memory"; color: settingsWindow.subtleColor }
                    MetricChoices { metricModel: memoryMetrics; Layout.fillWidth: true }
                    Label {
                        text: "DRAM voltage and frequency are not shown unless reliable local sensors expose them."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap; Layout.fillWidth: true
                    }
                }
            }

            ScrollView {
                id: gpuScroll
                clip: true
                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                contentWidth: availableWidth
                ColumnLayout {
                    width: gpuScroll.availableWidth
                    spacing: 10
                    Label { text: "GPU MONITORING"; color: settingsWindow.textColor; font.bold: true }
                    ReadableCheckBox {
                        text: "Show GPU section"
                        checked: (monitorPrefs.revision >= 0) && monitorPrefs.categoryEnabled("GPU")
                        onClicked: monitorPrefs.setCategoryEnabled("GPU", checked)
                    }
                    Label {
                        textFormat: Text.PlainText; text: sensorsModel.gpuModelName.length ? sensorsModel.gpuModelName : "GPU detection pending or unavailable"
                        color: settingsWindow.textColor
                        font.pixelSize: 15; font.bold: true
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }
                    Label { text: "CUSTOM GPU DISPLAY NAME"; color: settingsWindow.textColor; font.bold: true }
                    Label {
                        text: "Optional display label, saved for this PCI device identity only. Does not edit pci.ids or graphics drivers."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap; Layout.fillWidth: true
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        TextField {
                            id: gpuNameField
                            Layout.fillWidth: true
                            maximumLength: 96
                            placeholderText: "Use detected GPU name"
                            enabled: sensorsModel.gpuHardwareId.length > 0
                            onAccepted: monitorPrefs.setCustomHardwareName("GPU", sensorsModel.gpuHardwareId, text)
                        }
                        DarkButton {
                            text: "Apply"
                            enabled: sensorsModel.gpuHardwareId.length > 0
                            onClicked: monitorPrefs.setCustomHardwareName("GPU", sensorsModel.gpuHardwareId, gpuNameField.text)
                        }
                        DarkButton {
                            text: "Reset"
                            enabled: sensorsModel.gpuHardwareId.length > 0
                            onClicked: {
                                monitorPrefs.setCustomHardwareName("GPU", sensorsModel.gpuHardwareId, "")
                                gpuNameField.text = ""
                            }
                        }
                    }
                    Label { text: "GPU READINGS"; color: settingsWindow.textColor; font.bold: true }
                    MetricChoices { metricModel: gpuMetrics; Layout.fillWidth: true }
                    Label {
                        text: "CPU and GPU temperature readings can be switched independently in their own tabs. Only readings exposed by the GPU driver appear."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }

            ScrollView {
                id: diskScroll
                clip: true
                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                contentWidth: availableWidth
                ColumnLayout {
                    width: diskScroll.availableWidth
                    spacing: 10
                    Label { text: "DRIVE MONITORING"; color: settingsWindow.textColor; font.bold: true }
                    ReadableCheckBox {
                        text: "Show Drives section"
                        checked: (monitorPrefs.revision >= 0) && monitorPrefs.categoryEnabled("Disk")
                        onClicked: monitorPrefs.setCategoryEnabled("Disk", checked)
                    }
                    Label {
                        text: "Select mounted volumes. Root (/) stays enabled by default; other mounts are opt-in. Unmounted disks cannot provide filesystem usage."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap; Layout.fillWidth: true
                    }
                    Label {
                        visible: sensorsModel.driveVolumes.length === 0
                        text: "No mounted filesystems detected yet."
                        color: settingsWindow.subtleColor
                    }
                    Repeater {
                        model: sensorsModel.driveVolumes
                        delegate: Rectangle {
                            id: volumeBox
                            required property var modelData
                            property string mount: modelData.mount
                            Layout.fillWidth: true
                            implicitHeight: volumeLayout.implicitHeight + 18
                            radius: 6
                            color: "#1d2b3c"; border.color: "#334658"
                            ColumnLayout {
                                id: volumeLayout
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 9
                                spacing: 5
                                ReadableCheckBox {
                                    text: volumeBox.modelData.name
                                    checked: (monitorPrefs.revision >= 0) && monitorPrefs.driveEnabled(volumeBox.mount)
                                    onClicked: monitorPrefs.setDriveEnabled(volumeBox.mount, checked)
                                    Layout.fillWidth: true
                                }
                                Label {
                                    textFormat: Text.PlainText; text: volumeBox.modelData.filesystem + (volumeBox.modelData.device.length ? " · " + volumeBox.modelData.device : "")
                                    color: settingsWindow.subtleColor
                                    font.pixelSize: 11
                                    Layout.leftMargin: 28
                                    Layout.fillWidth: true
                                    elide: Text.ElideMiddle
                                }
                                GridLayout {
                                    columns: 3
                                    columnSpacing: 12
                                    rowSpacing: 2
                                    Layout.leftMargin: 24
                                    Layout.fillWidth: true
                                    Repeater {
                                        model: [
                                            {key: "usage", title: "Usage"},
                                            {key: "used", title: "Used space"},
                                            {key: "available", title: "Available"},
                                            {key: "read", title: "Read rate"},
                                            {key: "write", title: "Write rate"}
                                        ]
                                        delegate: ReadableCheckBox {
                                            required property var modelData
                                            text: modelData.title
                                            checked: (monitorPrefs.revision >= 0)
                                                     && monitorPrefs.driveMetricEnabled(volumeBox.mount, modelData.key)
                                            // Drive-enabled is an invokable, not a NOTIFY Q_PROPERTY.
                                            // Depend on revision so enabling a drive refreshes
                                            // its individual metric checkboxes immediately.
                                            enabled: (monitorPrefs.revision >= 0)
                                                     && monitorPrefs.driveEnabled(volumeBox.mount)
                                            onClicked: monitorPrefs.setDriveMetricEnabled(volumeBox.mount, modelData.key, checked)
                                        }
                                    }
                                }
                            }
                        }
                    }
                    Label {
                        text: "Read/write rates are shown only when Linux exposes usable block-device counters."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap; Layout.fillWidth: true
                    }
                }
            }

            ScrollView {
                id: networkScroll
                clip: true
                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                contentWidth: availableWidth
                ColumnLayout {
                    width: networkScroll.availableWidth
                    spacing: 9
                    Label { text: "NETWORK MONITORING"; color: settingsWindow.textColor; font.bold: true }
                    ReadableCheckBox {
                        text: "Show Network section"
                        checked: (monitorPrefs.revision >= 0) && monitorPrefs.categoryEnabled("Network")
                        onClicked: monitorPrefs.setCategoryEnabled("Network", checked)
                    }
                    Label {
                        text: "Physical adapters are shown by default. Select virtual adapters only if needed."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Label {
                        visible: monitorPrefs.networkAdapters.length === 0
                        text: "Looking for network interfaces…"
                        color: settingsWindow.subtleColor
                    }
                    Repeater {
                        model: monitorPrefs.networkAdapters
                        delegate: Rectangle {
                            id: adapterBox
                            required property string modelData
                            property string adapterName: modelData
                            Layout.fillWidth: true
                            implicitHeight: adapterLayout.implicitHeight + 18
                            radius: 6
                            color: "#1d2b3c"; border.color: "#334658"
                            ColumnLayout {
                                id: adapterLayout
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 9
                                spacing: 4
                                RowLayout {
                                    Layout.fillWidth: true
                                    ReadableCheckBox {
                                        id: showAdapter
                                        text: adapterBox.adapterName
                                        checked: (monitorPrefs.revision >= 0)
                                                 && monitorPrefs.networkAdapterEnabled(adapterBox.adapterName)
                                        onClicked: monitorPrefs.setNetworkAdapterEnabled(adapterBox.adapterName, checked)
                                        Layout.fillWidth: true
                                    }
                                    Label {
                                        text: monitorPrefs.networkAdapterIsPhysical(adapterBox.adapterName)
                                              ? "Physical" : "Virtual"
                                        color: settingsWindow.subtleColor
                                        font.pixelSize: 11
                                    }
                                }
                                RowLayout {
                                    Layout.leftMargin: 24
                                    spacing: 12
                                    ReadableCheckBox {
                                        text: "Download"
                                        enabled: showAdapter.checked
                                        checked: (monitorPrefs.revision >= 0)
                                                 && monitorPrefs.networkMetricEnabled(adapterBox.adapterName, "rx")
                                        onClicked: monitorPrefs.setNetworkMetricEnabled(adapterBox.adapterName, "rx", checked)
                                    }
                                    ReadableCheckBox {
                                        text: "Upload"
                                        enabled: showAdapter.checked
                                        checked: (monitorPrefs.revision >= 0)
                                                 && monitorPrefs.networkMetricEnabled(adapterBox.adapterName, "tx")
                                        onClicked: monitorPrefs.setNetworkMetricEnabled(adapterBox.adapterName, "tx", checked)
                                    }
                                    ReadableCheckBox {
                                        text: "Local IPv4"
                                        enabled: showAdapter.checked
                                        checked: (monitorPrefs.revision >= 0)
                                                 && monitorPrefs.networkMetricEnabled(adapterBox.adapterName, "ipv4")
                                        onClicked: monitorPrefs.setNetworkMetricEnabled(adapterBox.adapterName, "ipv4", checked)
                                    }
                                }
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        ReadableCheckBox {
                            text: "Show public IPv4 (api4.ipify.org)"
                            checked: monitorPrefs.publicIpVisible
                            onClicked: monitorPrefs.publicIpVisible = checked
                            Layout.fillWidth: true
                        }
                        DarkButton {
                            text: "Refresh public IPv4"
                            enabled: publicIp.enabled && !publicIp.busy
                            onClicked: publicIp.refresh()
                        }
                    }
                    Label {
                        text: "Public IPv4 is requested over HTTPS only when enabled. --no-public-ip overrides this preference. Status: " + publicIp.status
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }

            ScrollView {
                id: graphsScroll
                clip: true
                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                contentWidth: availableWidth
                ColumnLayout {
                    width: graphsScroll.availableWidth
                    spacing: 11
                    Label {
                        text: "VISUALIZATION DEFAULTS"
                        color: settingsWindow.textColor
                        font.bold: true
                    }
                    ReadableCheckBox {
                        text: "Show visualizations in the sidebar"
                        checked: graphPrefs.graphsVisible
                        onClicked: graphPrefs.graphsVisible = checked
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: "Optional line history"; color: settingsWindow.textColor }
                        ComboBox {
                            Layout.fillWidth: true
                            model: ["15 seconds", "30 seconds", "1 minute", "5 minutes", "15 minutes"]
                            currentIndex: [15, 30, 60, 300, 900].indexOf(graphPrefs.historySeconds)
                            onActivated: function(index) {
                                graphPrefs.historySeconds = [15, 30, 60, 300, 900][index]
                            }
                        }
                    }
                    Label {
                        text: "History fills gradually after launch; up to 15 minutes stays in memory only."
                        color: settingsWindow.subtleColor
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: "Line thickness: " + graphPrefs.lineThickness.toFixed(1) + " px"
                            color: settingsWindow.textColor
                        }
                        Slider {
                            Layout.fillWidth: true
                            from: 1; to: 5; stepSize: 0.5
                            value: graphPrefs.lineThickness
                            onMoved: graphPrefs.lineThickness = value
                        }
                    }
                    ReadableCheckBox {
                        text: "Show horizontal grid lines"
                        checked: graphPrefs.gridVisible
                        onClicked: graphPrefs.gridVisible = checked
                    }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: "#405469" }
                    Label { text: "DEFAULT GRAPH COLOUR"; font.bold: true; color: settingsWindow.textColor }
                    RowLayout {
                        Layout.fillWidth: true
                        Rectangle {
                            Layout.preferredWidth: 30; Layout.preferredHeight: 26
                            color: graphPrefs.globalColor; radius: 3; border.color: "#7c8e9f"
                        }
                        TextField {
                            id: graphGlobalColorField
                            Layout.fillWidth: true
                            text: graphPrefs.globalColor
                            maximumLength: 7
                            onAccepted: settingsWindow.applyGraphGlobalColor()
                        }
                        DarkButton { text: "Apply"; onClicked: settingsWindow.applyGraphGlobalColor() }
                        DarkButton {
                            text: "Choose…"
                            onClicked: {
                                graphColorPicker.groupId = ""
                                graphColorPicker.selectedColor = graphPrefs.globalColor
                                graphColorPicker.open()
                            }
                        }
                    }
                    Label {
                        visible: settingsWindow.graphColorError.length > 0
                        text: settingsWindow.graphColorError
                        color: "#ffacaf"
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: ["#67B7F7", "#F59E0B", "#EF4444", "#22C55E", "#A855F7", "#EC4899", "#FFFFFF"]
                            delegate: DarkButton {
                                id: swatchButton
                                required property string modelData
                                Layout.preferredWidth: 35
                                Layout.preferredHeight: 35
                                ToolTip.visible: hovered
                                ToolTip.text: modelData
                                onClicked: graphPrefs.globalColor = modelData
                                background: Rectangle {
                                    radius: 18
                                    color: swatchButton.modelData
                                    border.color: graphPrefs.globalColor.toUpperCase() === swatchButton.modelData ? "#ffffff" : "#637184"
                                    border.width: graphPrefs.globalColor.toUpperCase() === swatchButton.modelData ? 3 : 1
                                }
                            }
                        }
                        Item { Layout.fillWidth: true }
                    }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: "#405469" }
                    Label { text: "PER-SECTION VISUALIZATION"; font.bold: true; color: settingsWindow.textColor }
                    Label {
                        text: "Standard bars and readings are the default. Choose a line graph or no visualization per section. Colours apply to both bars and lines."
                        color: settingsWindow.subtleColor
                        Layout.fillWidth: true; wrapMode: Text.WordWrap
                    }
                    Repeater {
                        model: [
                            {key: "cpu", label: "CPU"}, {key: "ram", label: "RAM"},
                            {key: "gpu", label: "GPU"}, {key: "disk", label: "Drives"},
                            {key: "network", label: "Network"}
                        ]
                        delegate: RowLayout {
                            id: graphSectionRow
                            required property var modelData
                            readonly property string groupId: modelData.key
                            readonly property int graphRevision: graphPrefs.revision
                            readonly property string effectiveColor: (graphRevision >= 0)
                                ? graphPrefs.colorFor(groupId) : "#67B7F7"
                            Layout.fillWidth: true
                            spacing: 8
                            Label {
                                text: graphSectionRow.modelData.label
                                color: settingsWindow.textColor
                                Layout.preferredWidth: 90
                            }
                            ComboBox {
                                Layout.preferredWidth: 145
                                model: ["Standard", "Line graph", "None"]
                                currentIndex: {
                                    const mode = graphSectionRow.graphRevision >= 0
                                        ? graphPrefs.visualizationModeFor(graphSectionRow.groupId)
                                        : "standard"
                                    return mode === "line" ? 1 : mode === "none" ? 2 : 0
                                }
                                onActivated: function(index) {
                                    graphPrefs.setVisualizationModeFor(graphSectionRow.groupId,
                                        ["standard", "line", "none"][index])
                                }
                            }
                            Rectangle {
                                Layout.preferredWidth: 28; Layout.preferredHeight: 24
                                radius: 3; border.color: "#7c8e9f"
                                color: graphSectionRow.effectiveColor
                            }
                            Label {
                                text: graphSectionRow.effectiveColor
                                color: settingsWindow.subtleColor
                                Layout.fillWidth: true
                            }
                            DarkButton {
                                text: "Choose…"
                                onClicked: {
                                    graphColorPicker.groupId = graphSectionRow.groupId
                                    graphColorPicker.selectedColor = graphSectionRow.effectiveColor
                                    graphColorPicker.open()
                                }
                            }
                            DarkButton {
                                text: "Default"
                                enabled: (graphSectionRow.graphRevision >= 0)
                                    && graphPrefs.hasColorOverride(graphSectionRow.groupId)
                                onClicked: graphPrefs.clearSectionColor(graphSectionRow.groupId)
                            }
                        }
                    }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: "#405469" }
                    Label { text: "LIVE STYLE PREVIEW"; font.bold: true; color: settingsWindow.textColor }
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 78
                        radius: 5; color: "#182331"; border.color: "#405469"
                        Canvas {
                            id: graphStylePreview
                            anchors.fill: parent
                            anchors.margins: 6
                            readonly property int graphRevision: graphPrefs.revision
                            onGraphRevisionChanged: requestPaint()
                            onWidthChanged: requestPaint()
                            onHeightChanged: requestPaint()
                            onPaint: {
                                const context = getContext("2d")
                                context.clearRect(0, 0, width, height)
                                if (width < 10 || height < 10) return
                                if (graphPrefs.gridVisible) {
                                    context.beginPath()
                                    context.strokeStyle = "#556779"
                                    context.lineWidth = 0.5
                                    for (let y = 1; y < 4; ++y) {
                                        context.moveTo(0, height * y / 4)
                                        context.lineTo(width, height * y / 4)
                                    }
                                    context.stroke()
                                }
                                context.beginPath()
                                context.strokeStyle = graphPrefs.globalColor
                                context.lineWidth = graphPrefs.lineThickness
                                for (let i = 0; i <= 40; ++i) {
                                    const x = i * width / 40
                                    const y = height * (0.52 + 0.19 * Math.sin(i * 0.7)
                                        + 0.09 * Math.sin(i * 1.8))
                                    if (i === 0) context.moveTo(x, y)
                                    else context.lineTo(x, y)
                                }
                                context.stroke()
                            }
                        }
                    }
                    Label {
                        text: "Illustrative line preview, not live sensor data. Line thickness, grid and history settings apply only when a section uses Line graph."
                        color: settingsWindow.subtleColor
                        Layout.fillWidth: true; wrapMode: Text.WordWrap
                    }
                    DarkButton {
                        text: "Restore visualization defaults"
                        onClicked: graphPrefs.restoreDefaults()
                    }
                }
            }

            ScrollView {
                id: dockingScroll
                clip: true
                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                contentWidth: availableWidth
                ColumnLayout {
                    width: dockingScroll.availableWidth
                    spacing: 12
                    Label { text: "SIDEBAR POSITION"; color: settingsWindow.textColor; font.bold: true }
                    Label { text: dock.dockingState; color: settingsWindow.subtleColor }
                    Label { text: "Dock edge"; color: settingsWindow.textColor }
                    ComboBox {
                        Layout.fillWidth: true
                        model: ["Right", "Left"]
                        currentIndex: dock.edge === "right" ? 0 : 1
                        onActivated: function(index) {
                            dock.edge = index === 0 ? "right" : "left"
                        }
                    }
                    Label { text: "Display"; color: settingsWindow.textColor }
                    ComboBox {
                        Layout.fillWidth: true
                        model: dock.screens
                        currentIndex: dock.screenIndex
                        onActivated: function(index) {
                            dock.screenIndex = index
                        }
                    }
                    ReadableCheckBox {
                        text: "Reserve workspace at the edge"
                        checked: dock.reserveSpace
                        enabled: dock.layerMode
                        onToggled: dock.reserveSpace = checked
                    }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: "#405469" }
                    Label {
                        text: "BOTTOM PANEL CLEARANCE"
                        color: settingsWindow.textColor
                        font.bold: true
                    }
                    Label {
                        text: "Leave " + dock.bottomPanelClearance + " px clear for Plasma's auto-hiding bottom panel"
                        color: settingsWindow.textColor
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Slider {
                        id: bottomPanelSlider
                        Layout.fillWidth: true
                        enabled: dock.layerMode
                        from: 0
                        to: 160
                        stepSize: 4
                        snapMode: Slider.SnapAlways
                        value: dock.bottomPanelClearance
                        onMoved: dock.bottomPanelClearance = Math.round(value / 4) * 4
                        ToolTip.visible: pressed
                        ToolTip.text: Math.round(value) + " px"
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: "0 px (disabled)"
                            color: settingsWindow.subtleColor
                            font.pixelSize: 11
                        }
                        Item { Layout.fillWidth: true }
                        DarkButton {
                            text: "Default (56 px)"
                            enabled: dock.layerMode
                            onClicked: dock.bottomPanelClearance = 56
                        }
                    }
                    Label {
                        text: "Adjust until the entire Plasma taskbar, including its right end, can appear. This changes only the sidebar surface, not KDE panel settings."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }

            ScrollView {
                id: appearanceScroll
                clip: true
                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                contentWidth: availableWidth
                ColumnLayout {
                    id: appearanceContent
                    width: appearanceScroll.availableWidth
                    spacing: 12
                    Label { text: "SIDEBAR APPEARANCE"; color: settingsWindow.textColor; font.bold: true }
                    Label { text: "SIZE AND SPACING"; color: settingsWindow.textColor; font.bold: true }
                    Label { text: "Sidebar width (px)"; color: settingsWindow.textColor }
                    Label { text: "Width: " + dock.panelWidth + " px"; color: settingsWindow.textColor }
                    Slider {
                        id: widthSlider
                        Layout.fillWidth: true
                        from: 220
                        to: 600
                        stepSize: 5
                        live: false
                        value: dock.panelWidth
                        onPressedChanged: {
                            if (!pressed) {
                                dock.panelWidth = Math.round(valueAt(position) / 5) * 5
                                settingsWindow.widthError = ""
                            }
                        }
                    }
                    Label { text: "Exact width (px)"; color: settingsWindow.textColor }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        TextField {
                            id: widthField
                            Layout.preferredWidth: 130
                            text: String(dock.panelWidth)
                            selectByMouse: true
                            inputMethodHints: Qt.ImhDigitsOnly
                            horizontalAlignment: TextInput.AlignRight
                            onAccepted: settingsWindow.applyWidth()
                        }
                        Label { text: "px"; color: settingsWindow.subtleColor }
                        DarkButton { text: "Apply"; onClicked: settingsWindow.applyWidth() }
                        Item { Layout.fillWidth: true }
                    }
                    Connections {
                        target: dock
                        function onPanelWidthChanged() {
                            widthSlider.value = dock.panelWidth
                            if (!widthField.activeFocus) widthField.text = String(dock.panelWidth)
                        }
                    }
                    Label {
                        visible: settingsWindow.widthError.length > 0
                        text: settingsWindow.widthError
                        color: "#ffacaf"
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Label { text: "Section icons: " + dock.sectionIconSize + " px"; color: settingsWindow.textColor }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        SpinBox {
                            id: sectionIconSizeSpin
                            from: 12
                            to: 36
                            stepSize: 2
                            editable: true
                            value: dock.sectionIconSize
                            onValueModified: dock.sectionIconSize = value
                        }
                        Label { text: "12–36 px"; color: settingsWindow.subtleColor }
                        Item { Layout.fillWidth: true }
                        SectionIcon {
                            iconName: "cpu"
                            pixelSize: dock.sectionIconSize
                            Layout.preferredWidth: dock.sectionIconSize
                            Layout.preferredHeight: dock.sectionIconSize
                        }
                        Label { text: "Preview"; color: settingsWindow.subtleColor }
                    }
                    Label {
                        text: "Bundled monochrome icons; no system icon theme required."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: "#405469" }
                    Label { text: "Sidebar background"; color: settingsWindow.textColor }
                    ComboBox {
                        Layout.fillWidth: true
                        model: ["Solid bar", "Translucent bar", "Floating cards"]
                        currentIndex: dock.appearanceMode === "solid" ? 0 : dock.appearanceMode === "translucent" ? 1 : 2
                        onActivated: function(index) {
                            dock.appearanceMode = ["solid", "translucent", "floating"][index]
                        }
                    }
                    Label {
                        text: "Background opacity: " + dock.backgroundOpacity + "%"
                        visible: dock.appearanceMode === "translucent"
                        color: settingsWindow.textColor
                    }
                    Slider {
                        Layout.fillWidth: true
                        visible: dock.appearanceMode === "translucent"
                        from: 0; to: 100; stepSize: 5
                        value: dock.backgroundOpacity
                        onMoved: dock.backgroundOpacity = Math.round(value / 5) * 5
                    }
                    Label { text: "Card opacity: " + dock.cardOpacity + "%"; color: settingsWindow.textColor }
                    Slider {
                        Layout.fillWidth: true
                        from: 0; to: 100; stepSize: 5
                        value: dock.cardOpacity
                        onMoved: dock.cardOpacity = Math.round(value / 5) * 5
                    }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: "#405469" }
                    Label { text: "TYPOGRAPHY"; color: settingsWindow.textColor; font.bold: true }
                    Label {
                        text: "Choose an installed font using the compact searchable picker."
                        color: settingsWindow.subtleColor
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: "Font family"; color: settingsWindow.textColor }
                        Label {
                            text: dock.fontFamily
                            color: settingsWindow.textColor
                            font.bold: true
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                        DarkButton {
                            text: "Choose font…"
                            onClicked: settingsWindow.openFontChooser()
                        }
                    }
                    RowLayout {
                        Label { text: "Font size (px)"; color: settingsWindow.textColor }
                        TextField {
                            id: fontSizeField
                            Layout.preferredWidth: 95
                            text: String(dock.fontPixelSize)
                            validator: IntValidator { bottom: 8; top: 26 }
                            inputMethodHints: Qt.ImhDigitsOnly
                            onAccepted: settingsWindow.applyFontSize()
                        }
                        DarkButton { text: "Apply"; onClicked: settingsWindow.applyFontSize() }
                        Label { text: "8–26 px"; color: settingsWindow.subtleColor }
                    }
                    Label {
                        visible: settingsWindow.fontSizeError.length > 0
                        text: settingsWindow.fontSizeError
                        color: "#ffacaf"
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: "Text colour"; color: settingsWindow.textColor }
                        Rectangle {
                            Layout.preferredWidth: 28; Layout.preferredHeight: 25
                            color: dock.textColor; radius: 3; border.color: "#7c8e9f"
                        }
                        TextField {
                            id: textColorField
                            Layout.fillWidth: true
                            text: dock.textColor
                            maximumLength: 7
                            onAccepted: settingsWindow.applyTextColor()
                        }
                        DarkButton { text: "Apply"; onClicked: settingsWindow.applyTextColor() }
                        DarkButton {
                            text: "Choose…"
                            onClicked: { normalColorPicker.selectedColor = dock.textColor; normalColorPicker.open() }
                        }
                    }
                    Label {
                        visible: settingsWindow.textColorError.length > 0
                        text: settingsWindow.textColorError
                        color: "#ffacaf"
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: "Alert colour"; color: settingsWindow.textColor }
                        Rectangle {
                            Layout.preferredWidth: 28; Layout.preferredHeight: 25
                            color: dock.alertTextColor; radius: 3; border.color: "#7c8e9f"
                        }
                        TextField {
                            id: alertColorField
                            Layout.fillWidth: true
                            text: dock.alertTextColor
                            maximumLength: 7
                            onAccepted: settingsWindow.applyAlertColor()
                        }
                        DarkButton { text: "Apply"; onClicked: settingsWindow.applyAlertColor() }
                        DarkButton {
                            text: "Choose…"
                            onClicked: { alertColorPicker.selectedColor = dock.alertTextColor; alertColorPicker.open() }
                        }
                    }
                    Label {
                        visible: settingsWindow.alertColorError.length > 0
                        text: settingsWindow.alertColorError
                        color: "#ffacaf"
                    }
                    Label {
                        text: "Alert colour is saved for the upcoming threshold-alert feature."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    RowLayout {
                        Label { text: "Text alignment"; color: settingsWindow.textColor }
                        ComboBox {
                            Layout.preferredWidth: 180
                            model: ["Left", "Right"]
                            currentIndex: dock.textAlignment === "right" ? 1 : 0
                            onActivated: function(index) {
                                dock.textAlignment = index === 1 ? "right" : "left"
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: "Preview"; color: settingsWindow.subtleColor }
                        Rectangle {
                            Layout.fillWidth: true; Layout.preferredHeight: 48
                            radius: 6; color: "#1b2939"; border.color: "#405469"
                            Text {
                                anchors.fill: parent; anchors.margins: 8
                                text: "CPU   •   42.6°C     12.8%"
                                font.family: dock.fontFamily
                                font.pixelSize: dock.fontPixelSize
                                font.bold: true
                                color: dock.textColor
                                renderType: Text.NativeRendering
                                horizontalAlignment: dock.textAlignment === "right" ? Text.AlignRight : Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        DarkButton {
                            text: "Restore typography defaults"
                            onClicked: {
                                dock.fontFamily = Qt.application.font.family
                                dock.fontPixelSize = 12
                                dock.textColor = "#e6edf5"
                                dock.alertTextColor = "#ff4136"
                                dock.textAlignment = "left"
                            }
                        }
                    }
                    Label {
                        text: dock.layerMode ? "Workspace reservation remains active with a transparent background." :
                                               "Regular window preview. Docking and reservation require --layer-shell."
                        color: settingsWindow.subtleColor
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            DarkButton { text: "Close"; onClicked: settingsWindow.close() }
        }
    }
}
