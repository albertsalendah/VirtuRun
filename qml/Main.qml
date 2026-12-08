import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    visible: false
    width: 560
    height: 520
    title: "VirtuRun"

    SystemPalette { id: pal }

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

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        // Shown while a newly detected app waits for an answer.
        Rectangle {
            Layout.fillWidth: true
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

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: deviceManager.status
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

                // Back / Home for the app in the scrcpy window.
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
                        enabled: sessionControls.available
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
                            text: "Open in scrcpy"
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
            ColumnLayout {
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
                    text: "Applied the next time a scrcpy window opens. The size also updates "
                          + "by itself when you resize the window."
                }

                Button {
                    text: "Reset display settings"
                    onClicked: appSettings.resetDisplayDefaults()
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
                          + "Restart the app after changing the adb path."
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

                Item { Layout.fillHeight: true }
            }
        }
    }
}
