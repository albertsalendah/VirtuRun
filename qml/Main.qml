import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root

    // The settings panel at the right edge. Without a session the panel is the whole window.
    property bool panelOpen: false
    readonly property int panelWidth: 420

    // Opens or closes the panel. The window grows or shrinks by the panel's width, so the
    // phone keeps its size (when the window is maximized the phone gets less room instead).
    function setPanelOpen(open) {
        if (open === panelOpen)
            return
        panelOpen = open
        if (!scrcpyManager.viewerActive || visibility !== ApplicationWindow.Windowed)
            return
        width = Math.max(200, width + (open ? panelWidth : -panelWidth))
    }

    // The window shows up with a phone connected and nothing running: show the phone's screen.
    function maybeOpenScreen() {
        if (visible && appSettings.autoOpenScreen && appSettings.ownClient && !scrcpyManager.running
                && deviceManager.selectedSerial !== "" && launchPolicy.pendingPackage === "")
            scrcpyManager.startScreen(deviceManager.selectedSerial)
    }

    onVisibleChanged: maybeOpenScreen()

    visible: false
    width: 560
    height: 520
    title: "VirtuRun"

    SystemPalette { id: pal }

    Connections {
        target: scrcpyManager

        // A session starts in the own viewer: the window takes the shape of the phone.
        function onViewerStarting() {
            root.panelOpen = false
            root.width = appSettings.windowWidth
            root.height = appSettings.windowHeight + viewerBar.implicitHeight + viewerBar.Layout.margins * 2
        }
    }

    Connections {
        target: scrcpyManager

        function onViewerShown() { video.forceActiveFocus() }
    }

    Connections {
        target: deviceManager

        function onSelectedSerialChanged() { root.maybeOpenScreen() }
    }

    // Asks before an app is removed from the phone.
    Dialog {
        id: confirmUninstall

        property string pkg

        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: "Uninstall app?"
        standardButtons: Dialog.Yes | Dialog.Cancel
        onAccepted: uninstaller.uninstall(pkg)

        Label {
            text: "Remove " + confirmUninstall.pkg + " and its data from the phone?"
        }
    }

    // Any app of the phone, started on the virtual display (so it opens in the viewer).
    Popup {
        id: appsPopup

        parent: Overlay.overlay
        modal: true
        focus: true
        padding: 12
        width: Math.min(parent.width - 24, 420)
        height: Math.min(parent.height - 24, 560)
        x: (parent.width - width) / 2
        y: (parent.height - height) / 2

        onOpened: {
            searchField.text = ""
            appLister.filter = ""
            appLister.load()
            searchField.forceActiveFocus()
        }
        onClosed: video.forceActiveFocus()

        function start(pkg) {
            sessionControls.startApp(pkg)
            close()
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 8

            TextField {
                id: searchField
                Layout.fillWidth: true
                placeholderText: "Search apps"
                onTextChanged: appLister.filter = text
                // Enter starts the first match.
                onAccepted: if (appLister.apps.length > 0) appsPopup.start(appLister.apps[0].package)
            }

            Label {
                Layout.fillWidth: true
                visible: appLister.loading
                opacity: 0.7
                text: "Loading the apps of the phone..."
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                visible: appLister.error !== ""
                text: appLister.error
            }

            ListView {
                id: appList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: appLister.apps
                ScrollBar.vertical: ScrollBar {}

                delegate: ItemDelegate {
                    required property var modelData

                    width: ListView.view.width
                    onClicked: appsPopup.start(modelData.package)

                    contentItem: RowLayout {
                        spacing: 12

                        // The app's first letter on a colour taken from its package name
                        // (the same app always gets the same colour).
                        Rectangle {
                            id: tile
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            radius: 8

                            function hueOf(text) {
                                var h = 0
                                for (var i = 0; i < text.length; ++i)
                                    h = (h * 31 + text.charCodeAt(i)) % 360
                                return h / 360
                            }

                            readonly property real hue: hueOf(modelData.package)
                            color: Qt.hsla(hue, 0.45, 0.82, 1)

                            Label {
                                anchors.centerIn: parent
                                color: Qt.hsla(tile.hue, 0.5, 0.25, 1)
                                font.pixelSize: 18
                                text: modelData.name.length > 0 ? modelData.name.charAt(0).toUpperCase() : "?"
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Label {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: modelData.name
                            }
                            Label {
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                                opacity: 0.6
                                font.pixelSize: 11
                                text: modelData.package
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    opacity: 0.7
                    text: appList.count + (appList.count === 1 ? " app" : " apps")
                }
                Button {
                    text: "Refresh"
                    enabled: !appLister.loading
                    onClicked: appLister.refresh()
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Shown while a newly detected app waits for an answer (on top of the phone as well).
        Rectangle {
            Layout.fillWidth: true
            Layout.margins: 12
            implicitHeight: bannerRow.implicitHeight + 24
            radius: 6
            color: pal.highlight
            visible: launchPolicy.pendingPackage !== ""

            RowLayout {
                id: bannerRow
                anchors.fill: parent
                anchors.margins: 12
                spacing: 12

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: pal.highlightedText
                    text: "New app detected: " + launchPolicy.pendingPackage
                          + (launchPolicy.pendingCount > 1
                             ? "  (+" + (launchPolicy.pendingCount - 1) + " waiting)" : "")
                }
                Button {
                    text: "Allow"
                    onClicked: launchPolicy.allowPending()
                }
                Button {
                    text: "Ignore"
                    onClicked: launchPolicy.ignorePending()
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // --- The phone ---
            ColumnLayout {
                id: phoneArea
                clip: true
                Layout.fillWidth: true
                Layout.fillHeight: true
                // Without a session the phone takes no room. Widths are used here, not
                // "visible": a RowLayout reacts to a change of visibility one step late.
                Layout.minimumWidth: 0
                Layout.maximumWidth: scrcpyManager.viewerActive ? Number.POSITIVE_INFINITY : 0
                spacing: 0

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: "black"

                    VideoItem {
                        id: video
                        objectName: "video"
                        anchors.fill: parent
                        cropBottom: scrcpyManager.cropBottom
                    }
                }

                RowLayout {
                    id: viewerBar
                    Layout.fillWidth: true
                    Layout.margins: 4
                    spacing: 2

                    IconButton {
                        tip: "Back"
                        path: "M20 11H7.83l5.59-5.59L12 4l-8 8 8 8 1.41-1.41L7.83 13H20v-2z"
                        enabled: sessionControls.available
                        onClicked: sessionControls.back()
                    }
                    IconButton {
                        tip: "Home"
                        path: "M10 20v-6h4v6h5v-8h3L12 3 2 12h3v8z"
                        enabled: sessionControls.available
                        onClicked: sessionControls.home()
                    }
                    IconButton {
                        tip: "Open the tested app again"
                        path: "M19 19H5V5h7V3H5c-1.11 0-2 .9-2 2v14c0 1.1.89 2 2 2h14c1.1 0 2-.9 2-2v-7h-2v7zM14 3v2h3.59l-9.83 9.83 1.41 1.41L19 6.41V10h2V3h-7z"
                        enabled: sessionControls.canOpenApp
                        onClicked: sessionControls.openApp()
                    }
                    IconButton {
                        tip: "Apps"
                        path: "M4 8h4V4H4v4zm6 12h4v-4h-4v4zm-6 0h4v-4H4v4zm0-6h4v-4H4v4zm6 0h4v-4h-4v4zm6-10v4h4V4h-4zm-6 4h4V4h-4v4zm6 6h4v-4h-4v4zm0 6h4v-4h-4v4z"
                        enabled: sessionControls.available
                        onClicked: appsPopup.open()
                    }
                    Item { Layout.fillWidth: true }
                    IconButton {
                        tip: "Settings"
                        path: "M19.14 12.94c.04-.3.06-.61.06-.94 0-.32-.02-.64-.07-.94l2.03-1.58c.18-.14.23-.41.12-.61l-1.92-3.32c-.12-.22-.37-.29-.59-.22l-2.39.96c-.5-.38-1.03-.7-1.62-.94l-.36-2.54c-.04-.24-.24-.41-.48-.41h-3.84c-.24 0-.43.17-.47.41l-.36 2.54c-.59.24-1.13.57-1.62.94l-2.39-.96c-.22-.08-.47 0-.59.22L2.74 8.87c-.12.21-.08.47.12.61l2.03 1.58c-.05.3-.09.63-.09.94s.02.64.07.94l-2.03 1.58c-.18.14-.23.41-.12.61l1.92 3.32c.12.22.37.29.59.22l2.39-.96c.5.38 1.03.7 1.62.94l.36 2.54c.05.24.24.41.48.41h3.84c.24 0 .44-.17.47-.41l.36-2.54c.59-.24 1.13-.56 1.62-.94l2.39.96c.22.08.47 0 .59-.22l1.92-3.32c.12-.22.07-.47-.12-.61l-2.01-1.58zM12 15.6c-1.98 0-3.6-1.62-3.6-3.6s1.62-3.6 3.6-3.6 3.6 1.62 3.6 3.6-1.62 3.6-3.6 3.6z"
                        onClicked: root.setPanelOpen(!root.panelOpen)
                    }
                }
            }

            // --- The settings panel (devices, apps, settings) ---
            Item {
                id: panel
                readonly property bool shown: root.panelOpen || !scrcpyManager.viewerActive
                clip: true
                Layout.fillHeight: true
                Layout.fillWidth: !scrcpyManager.viewerActive
                Layout.minimumWidth: 0
                Layout.preferredWidth: shown ? root.panelWidth : 0
                Layout.maximumWidth: shown ? Number.POSITIVE_INFINITY : 0

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 12

                    TabBar {
                        id: tabs
                        Layout.fillWidth: true
                        TabButton { text: "Devices" }
                        TabButton { text: "Apps" }
                        TabButton { text: "Settings" }
                    }

                    StackLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        currentIndex: tabs.currentIndex

                        // --- Devices ---
                        ColumnLayout {
                            spacing: 12

                            // adb cannot be started: how to install it.
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: adbNotice.implicitHeight + 24
                                radius: 6
                                color: pal.highlight
                                visible: adbChecker.missing

                                ColumnLayout {
                                    id: adbNotice
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    spacing: 8

                                    Label {
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        color: pal.highlightedText
                                        text: adbChecker.message
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        color: pal.highlightedText
                                        text: adbChecker.installCommand !== ""
                                              ? "Install it with this command:"
                                              : "Install the Android platform-tools and make sure adb is in PATH, "
                                                + "or set the adb path in Settings."
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        visible: adbChecker.installCommand !== ""

                                        TextField {
                                            Layout.fillWidth: true
                                            readOnly: true
                                            selectByMouse: true
                                            font.family: "monospace"
                                            text: adbChecker.installCommand
                                        }
                                        Button {
                                            text: "Copy"
                                            onClicked: adbChecker.copyCommand()
                                        }
                                        Button {
                                            text: "Install"
                                            visible: adbChecker.canInstall
                                            enabled: !adbChecker.busy
                                            onClicked: adbChecker.install()
                                        }
                                    }
                                    Button {
                                        text: "Check again"
                                        enabled: !adbChecker.busy
                                        onClicked: adbChecker.check()
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    // The adb notice above already says it when adb is missing.
                                    text: adbChecker.missing ? "" : deviceManager.status
                                }
                                // The phone's screen in the viewer, without running an app from Android Studio.
                                Button {
                                    text: "Open screen"
                                    enabled: deviceManager.selectedSerial !== "" && !scrcpyManager.running
                                    onClicked: scrcpyManager.startScreen(deviceManager.selectedSerial)
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                text: launchWatcher.lastLaunch
                                      ? "Last launch detected: " + launchWatcher.lastLaunch
                                      : "Waiting for a launch from Android Studio..."
                            }

                            RowLayout {
                                Layout.fillWidth: true

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    text: scrcpyManager.status
                                }
                                Button {
                                    text: "Stop"
                                    enabled: scrcpyManager.running
                                    onClicked: scrcpyManager.stop()
                                }
                            }

                            // Back / Home for the app in the session.
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Button {
                                    text: "Back"
                                    enabled: sessionControls.available
                                    onClicked: sessionControls.back()
                                }
                                Button {
                                    text: "Home"
                                    enabled: sessionControls.available
                                    onClicked: sessionControls.home()
                                }
                                Button {
                                    text: "Open app"
                                    enabled: sessionControls.canOpenApp
                                    onClicked: sessionControls.openApp()
                                }
                                Item { Layout.fillWidth: true }
                            }

                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                opacity: 0.7
                                visible: text !== ""
                                text: sessionControls.status
                            }

                            ListView {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                model: deviceManager.devices

                                delegate: ItemDelegate {
                                    required property var modelData

                                    width: ListView.view.width
                                    enabled: modelData.usable
                                    highlighted: modelData.serial === deviceManager.selectedSerial
                                    text: (modelData.model ? modelData.model + " (" + modelData.serial + ")"
                                                           : modelData.serial)
                                          + "  ·  " + modelData.transport + "  ·  " + modelData.state
                                    onClicked: deviceManager.selectDevice(modelData.serial)
                                }
                            }

                            Button {
                                text: "Refresh"
                                onClicked: deviceManager.refresh()
                            }
                        }

                        // --- Apps ---
                        ColumnLayout {
                            spacing: 12

                            Switch {
                                text: "Pop up this window when a new app is detected"
                                checked: launchPolicy.popupWindow
                                onToggled: launchPolicy.popupWindow = checked
                            }

                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                opacity: 0.7
                                text: "When off, a tray notification is shown instead. Click it to answer."
                            }

                            Label {
                                text: "Remembered apps"
                                font.bold: true
                            }

                            ListView {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                spacing: 4
                                model: launchPolicy.rules

                                delegate: RowLayout {
                                    required property var modelData

                                    width: ListView.view.width

                                    Label {
                                        Layout.fillWidth: true
                                        elide: Text.ElideMiddle
                                        text: modelData.package
                                    }
                                    Switch {
                                        text: "Open in viewer"
                                        checked: modelData.allowed
                                        onToggled: launchPolicy.setAllowed(modelData.package, checked)
                                    }
                                    Button {
                                        text: "Uninstall"
                                        enabled: !uninstaller.busy && deviceManager.selectedSerial !== ""
                                        onClicked: {
                                            confirmUninstall.pkg = modelData.package
                                            confirmUninstall.open()
                                        }
                                    }
                                    Button {
                                        text: "Forget"
                                        onClicked: launchPolicy.forget(modelData.package)
                                    }
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                visible: text !== ""
                                text: uninstaller.status
                            }
                        }

                        // --- Settings ---
                        ScrollView {
                            id: settingsScroll
                            clip: true
                            contentWidth: availableWidth

                            ColumnLayout {
                                width: settingsScroll.availableWidth
                                spacing: 12

                                Label {
                                    text: "Display"
                                    font.bold: true
                                }

                                GridLayout {
                                    columns: 2
                                    columnSpacing: 12
                                    rowSpacing: 8

                                    Label { text: "DPI" }
                                    SpinBox {
                                        editable: true
                                        from: 72
                                        to: 1000
                                        stepSize: 10
                                        value: appSettings.dpi
                                        onValueModified: appSettings.dpi = value
                                    }

                                    Label { text: "Window size" }
                                    RowLayout {
                                        SpinBox {
                                            editable: true
                                            from: 100
                                            to: 8000
                                            stepSize: 10
                                            value: appSettings.windowWidth
                                            onValueModified: appSettings.windowWidth = value
                                        }
                                        Label { text: "×" }
                                        SpinBox {
                                            editable: true
                                            from: 100
                                            to: 8000
                                            stepSize: 10
                                            value: appSettings.windowHeight
                                            onValueModified: appSettings.windowHeight = value
                                        }
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    opacity: 0.7
                                    text: "Applied the next time the app opens. The size also updates "
                                          + "by itself when you resize the window."
                                }

                                Button {
                                    text: "Reset display settings"
                                    onClicked: appSettings.resetDisplayDefaults()
                                }

                                Label {
                                    Layout.topMargin: 8
                                    text: "Viewer"
                                    font.bold: true
                                }

                                Switch {
                                    text: "Show the app in VirtuRun's own viewer"
                                    checked: appSettings.ownClient
                                    onToggled: appSettings.ownClient = checked
                                }

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    opacity: 0.7
                                    text: "When off, a window of the scrcpy program is used instead. "
                                          + "Applied the next time an app opens."
                                }

                                Switch {
                                    text: "Hide the phone's navigation bar"
                                    checked: appSettings.hideNavigationBar
                                    onToggled: appSettings.hideNavigationBar = checked
                                }

                                Switch {
                                    text: "Open the phone's screen when the window opens"
                                    checked: appSettings.autoOpenScreen
                                    onToggled: appSettings.autoOpenScreen = checked
                                }

                                Switch {
                                    text: "Keep Android Studio connected to the app"
                                    checked: appSettings.keepAttached
                                    onToggled: appSettings.keepAttached = checked
                                }

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    opacity: 0.7
                                    text: "Moves the app that Android Studio started onto the phone's virtual "
                                          + "display, so Stop, the debugger and logcat keep working. If the move "
                                          + "does not work on a phone, the app is restarted there instead."
                                }

                                Label {
                                    Layout.topMargin: 8
                                    text: "Programs"
                                    font.bold: true
                                }

                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: 2
                                    columnSpacing: 12
                                    rowSpacing: 8

                                    Label { text: "scrcpy" }
                                    TextField {
                                        Layout.fillWidth: true
                                        placeholderText: "scrcpy"
                                        text: appSettings.scrcpyPath
                                        onEditingFinished: appSettings.scrcpyPath = text
                                    }

                                    Label { text: "adb" }
                                    TextField {
                                        Layout.fillWidth: true
                                        placeholderText: "adb"
                                        text: appSettings.adbPath
                                        onEditingFinished: appSettings.adbPath = text
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    opacity: 0.7
                                    text: "Use a full path if the program isn't in PATH. "
                                          + "The scrcpy program is only used when the own viewer is off."
                                }

                                Label {
                                    Layout.topMargin: 8
                                    text: "General"
                                    font.bold: true
                                }

                                Switch {
                                    text: "Show a notification when the app starts"
                                    checked: appSettings.startupNotification
                                    onToggled: appSettings.startupNotification = checked
                                }

                                Switch {
                                    text: "Start VirtuRun when I log in"
                                    checked: appSettings.startWithLogin
                                    onToggled: appSettings.startWithLogin = checked
                                }

                                Label {
                                    Layout.topMargin: 8
                                    text: "Updates"
                                    font.bold: true
                                }

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    opacity: 0.7
                                    text: "Installed version: " + updater.installed
                                }

                                // A Flow, not a RowLayout: hidden buttons take no room.
                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Button {
                                        text: "Check for updates"
                                        enabled: !updater.busy
                                        onClicked: updater.check()
                                    }
                                    Button {
                                        text: "Update"
                                        visible: updater.state === "available" && updater.canInstall
                                        enabled: !updater.busy
                                        onClicked: updater.update()
                                    }
                                    Button {
                                        text: "Open GitHub"
                                        visible: updater.state === "available" && !updater.canInstall
                                        onClicked: Qt.openUrlExternally(updater.repoUrl)
                                    }
                                    Button {
                                        text: "Restart VirtuRun"
                                        visible: updater.state === "done"
                                        onClicked: updater.restart()
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    visible: text !== ""
                                    text: updater.message
                                }

                                // The last lines of the build or install output.
                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WrapAnywhere
                                    visible: updater.log !== "" && (updater.busy || updater.state === "error")
                                    opacity: 0.7
                                    font.family: "monospace"
                                    font.pixelSize: 11
                                    text: updater.log
                                }

                                Switch {
                                    text: "Check for updates when VirtuRun starts"
                                    checked: appSettings.checkUpdatesAtStart
                                    onToggled: appSettings.checkUpdatesAtStart = checked
                                }

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    opacity: 0.7
                                    text: "Checking asks GitHub (api.github.com) once. Update builds the newest "
                                          + "version from the project's GitHub page and installs it with your "
                                          + "password (Arch-based systems with git, cmake and ninja installed)."
                                }
                            }
                        }
                    }
                }
            }

        }
    }
}
