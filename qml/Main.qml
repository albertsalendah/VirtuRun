import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root

    // True while the settings are shown instead of the phone.
    property bool settingsOpen: false
    // The phone is shown while a session runs in the own viewer.
    readonly property bool viewing: scrcpyManager.viewerActive && !settingsOpen

    visible: false
    width: 560
    height: 520
    title: "VirtuRun"

    SystemPalette { id: pal }

    Connections {
        target: scrcpyManager

        // A session starts in the own viewer: the window takes the shape of the phone.
        function onViewerStarting() {
            root.settingsOpen = false
            root.width = appSettings.windowWidth
            root.height = appSettings.windowHeight + viewerBar.implicitHeight + viewerBar.Layout.margins * 2
        }
    }

    onViewingChanged: if (viewing) video.forceActiveFocus()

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

                    contentItem: ColumnLayout {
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

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    opacity: 0.7
                    text: appList.count + " apps"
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

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.viewing ? 1 : 0

            // --- Settings page (devices, apps, settings) ---
            Item {
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 12

                    Button {
                        text: "◀  Back to the app"
                        visible: scrcpyManager.viewerActive
                        onClicked: root.settingsOpen = false
                    }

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

                            RowLayout {
                                Layout.fillWidth: true

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    text: deviceManager.status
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
                                          + "Restart the app after changing the adb path. "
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
                            }
                        }
                    }
                }
            }

            // --- The phone ---
            ColumnLayout {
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
                    spacing: 6

                    Button {
                        text: "Back"
                        focusPolicy: Qt.NoFocus // keep the keyboard on the phone
                        enabled: sessionControls.available
                        onClicked: sessionControls.back()
                    }
                    Button {
                        text: "Home"
                        focusPolicy: Qt.NoFocus
                        enabled: sessionControls.available
                        onClicked: sessionControls.home()
                    }
                    Button {
                        text: "Open app"
                        focusPolicy: Qt.NoFocus
                        enabled: sessionControls.canOpenApp
                        onClicked: sessionControls.openApp()
                    }
                    Button {
                        text: "Apps"
                        focusPolicy: Qt.NoFocus
                        enabled: sessionControls.available
                        onClicked: appsPopup.open()
                    }
                    Item { Layout.fillWidth: true }
                    Button {
                        text: "Settings"
                        focusPolicy: Qt.NoFocus
                        onClicked: root.settingsOpen = true
                    }
                }
            }
        }
    }
}
