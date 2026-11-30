import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import UzakMasaustu

GroupBox {
    id: root
    title: qsTr("Connect to a remote computer")

    readonly property bool busy: Viewer.state !== Viewer.Idle

    function connectNow(address) {
        if (address.trim().length > 0)
            Viewer.connectTo(address)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        Label {
            text: qsTr("IP address or computer name (optionally with :port):")
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        RowLayout {
            Layout.fillWidth: true
            TextField {
                id: addressField
                placeholderText: qsTr("e.g. 192.168.1.20")
                Layout.fillWidth: true
                enabled: !root.busy
                onAccepted: root.connectNow(text)
            }
            Button {
                text: root.busy ? qsTr("Cancel") : qsTr("Connect")
                highlighted: !root.busy
                onClicked: root.busy ? Viewer.disconnectFromHost() : root.connectNow(addressField.text)
            }
        }

        RowLayout {
            visible: Viewer.state === Viewer.Connecting || Viewer.state === Viewer.Authenticating
            BusyIndicator { running: parent.visible; implicitWidth: 28; implicitHeight: 28 }
            Label {
                text: Viewer.state === Viewer.Authenticating ? qsTr("Checking the PIN...")
                                                             : qsTr("Connecting to %1...").arg(Viewer.hostAddress)
            }
        }

        Label {
            visible: Viewer.errorString.length > 0 && Viewer.state === Viewer.Idle
            text: Viewer.errorString
            color: "#d9534f"
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        Label {
            text: qsTr("Computers on this network")
            font.bold: true
            Layout.topMargin: 8
        }

        Label {
            visible: Discovery.hosts.length === 0
            text: Discovery.listening
                  ? qsTr("No computers found yet. The other computer must have \"Allow remote connections\" turned on.")
                  : qsTr("Network discovery is unavailable (the port is in use).")
            wrapMode: Text.Wrap
            opacity: 0.7
            Layout.fillWidth: true
        }

        Repeater {
            model: Discovery.hosts
            delegate: ItemDelegate {
                required property var modelData
                Layout.fillWidth: true
                enabled: !root.busy
                contentItem: ColumnLayout {
                    spacing: 2
                    Label { text: modelData.name; font.bold: true }
                    Label {
                        text: modelData.address + (modelData.port === 45455 ? "" : ":" + modelData.port)
                              + "   •   " + modelData.fingerprint
                        opacity: 0.7
                        font.family: "Consolas"
                    }
                }
                onClicked: {
                    const addr = modelData.port === 45455 ? modelData.address
                                                         : modelData.address + ":" + modelData.port
                    addressField.text = addr
                    root.connectNow(addr)
                }
            }
        }

        TransferList {
            transfers: Viewer.transfers
            Layout.fillWidth: true
        }
    }
}
