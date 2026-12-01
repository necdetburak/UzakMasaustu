import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import UzakMasaustu

GroupBox {
    id: root
    title: qsTr("This computer")

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        RowLayout {
            Switch {
                text: qsTr("Allow remote connections")
                checked: Host.enabled
                onToggled: {
                    Host.enabled = checked
                    checked = Qt.binding(() => Host.enabled)
                }
            }
            BusyIndicator {
                running: Host.starting
                visible: running
                implicitWidth: 24
                implicitHeight: 24
            }
            Label {
                visible: Host.starting
                text: qsTr("Starting the service...")
                opacity: 0.7
            }
        }

        Label {
            visible: Host.enabled
            text: qsTr("Keep this app open: closing it stops sharing.")
            wrapMode: Text.Wrap
            opacity: 0.7
            font.pixelSize: 12
            Layout.fillWidth: true
        }

        Label {
            visible: Host.errorString.length > 0
            text: Host.errorString
            color: "#d9534f"
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        Label {
            visible: !Host.enabled
            text: qsTr("Turn this on to let another computer view and control this screen.")
            wrapMode: Text.Wrap
            opacity: 0.8
            Layout.fillWidth: true
        }

        GridLayout {
            visible: Host.enabled
            columns: 2
            columnSpacing: 16
            rowSpacing: 8
            Layout.fillWidth: true

            Label { text: qsTr("Computer name:") }
            Label { text: Host.hostName; font.bold: true }

            Label { text: qsTr("Address:") }
            Label {
                text: Host.addresses.length > 0
                      ? Host.addresses.map(a => Host.port === 45455 ? a : a + ":" + Host.port).join("\n")
                      : qsTr("No network connection")
                font.bold: true
                textFormat: Text.PlainText
            }

            Label { text: qsTr("PIN:") }
            RowLayout {
                Label {
                    text: Host.pin
                    font.pixelSize: 28
                    font.bold: true
                    font.family: "Consolas"
                }
                ToolButton {
                    text: "↻"
                    font.pixelSize: 18
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Generate a new PIN")
                    onClicked: Host.regeneratePin()
                }
            }

            Label { text: qsTr("Security code:") }
            Label {
                text: Host.fingerprint
                font.family: "Consolas"
                ToolTip.visible: fpHover.hovered
                ToolTip.text: qsTr("The connecting person should see the same code on their screen.")
                HoverHandler { id: fpHover }
            }
        }

        Frame {
            visible: Host.enabled
            Layout.fillWidth: true

            ColumnLayout {
                anchors.fill: parent
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.bold: true
                    text: {
                        switch (Host.status) {
                        case Host.Waiting: return qsTr("Waiting for a connection...")
                        case Host.Authenticating:
                            return qsTr("%1 is connecting and entering the PIN...")
                                .arg(Host.viewerName.length ? Host.viewerName : Host.viewerAddress)
                        case Host.Connected:
                            return qsTr("Connected: %1 (%2)").arg(Host.viewerName).arg(Host.viewerAddress)
                        default: return ""
                        }
                    }
                }
                Label {
                    visible: Host.status === Host.Connected && Host.encoderName.length > 0
                    text: qsTr("Encoder: %1").arg(Host.encoderName)
                    opacity: 0.7
                }
                CheckBox {
                    text: qsTr("Allow mouse and keyboard control")
                    checked: Host.allowControl
                    onToggled: {
                        Host.allowControl = checked
                        checked = Qt.binding(() => Host.allowControl)
                    }
                }
                RowLayout {
                    visible: Host.status === Host.Connected || Host.status === Host.Authenticating
                    Button {
                        text: qsTr("Disconnect")
                        onClicked: Host.disconnectViewer()
                    }
                    Button {
                        text: qsTr("Send file...")
                        enabled: Host.transfers.available
                        onClicked: fileDialog.open()
                    }
                }
            }
        }

        TransferList {
            transfers: Host.transfers
            Layout.fillWidth: true
        }

        // --- Security -------------------------------------------------------
        Label {
            text: qsTr("Security")
            font.bold: true
            Layout.topMargin: 8
        }

        CheckBox {
            text: qsTr("Accept connections only from the local network")
            checked: Host.lanOnly
            onToggled: {
                Host.lanOnly = checked
                checked = Qt.binding(() => Host.lanOnly)
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Home/office networks and VPNs such as Tailscale are allowed; connections from the internet are refused.")
        }

        Label {
            text: Host.hasPassword
                  ? qsTr("Permanent password: set. It works like the PIN, also when nobody is at this computer.")
                  : qsTr("Permanent password: not set. Set one to connect when nobody can read the PIN (e.g. lock screen).")
            wrapMode: Text.Wrap
            opacity: 0.8
            Layout.fillWidth: true
        }
        RowLayout {
            Layout.fillWidth: true
            TextField {
                id: passwordField
                Layout.fillWidth: true
                echoMode: TextInput.Password
                placeholderText: qsTr("New password (at least 8 characters)")
            }
            Button {
                text: qsTr("Save")
                enabled: passwordField.text.length >= 8
                onClicked: {
                    Host.setPassword(passwordField.text)
                    passwordField.text = ""
                }
            }
            Button {
                text: qsTr("Remove")
                visible: Host.hasPassword
                onClicked: Host.clearPassword()
            }
        }

        // --- Background service ---------------------------------------------
        Label {
            text: qsTr("Background service")
            font.bold: true
            Layout.topMargin: 8
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: Host.serviceMode
                  ? qsTr("Running while this app is open. The UAC prompt, lock/sign-in screen and Ctrl+Alt+Del can be controlled. It stops when you quit the app.")
                  : Host.serviceInstalled
                    ? qsTr("Installed. Starting...")
                    : qsTr("Not installed. Install it to control the UAC prompt, the lock/sign-in screen and to send Ctrl+Alt+Del. Requires administrator permission.")
        }
        RowLayout {
            Button {
                text: Host.serviceInstalled ? qsTr("Reinstall service") : qsTr("Install service")
                enabled: !Host.serviceBusy
                onClicked: Host.installService()
            }
            Button {
                visible: Host.serviceInstalled
                text: qsTr("Remove service")
                enabled: !Host.serviceBusy
                onClicked: Host.uninstallService()
            }
            BusyIndicator {
                running: Host.serviceBusy
                visible: running
                implicitWidth: 28
                implicitHeight: 28
            }
        }
        Label {
            visible: Host.serviceMessage.length > 0
            text: Host.serviceMessage
            wrapMode: Text.Wrap
            opacity: 0.8
            Layout.fillWidth: true
        }
    }

    FileDialog {
        id: fileDialog
        title: qsTr("Choose files to send")
        fileMode: FileDialog.OpenFiles
        onAccepted: Host.transfers.sendFiles(selectedFiles)
    }
}
