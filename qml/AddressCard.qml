pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import UzakMasaustu

// "This computer's IP addresses": local (LAN) and external (public).
Frame {
    id: card

    // Port shown next to the addresses when it isn't the default.
    readonly property string portSuffix: Host.port > 0 && Host.port !== 45455 ? ":" + Host.port : ""

    GridLayout {
        anchors.fill: parent
        columns: 3
        columnSpacing: 12
        rowSpacing: 6

        // --- Local -------------------------------------------------------------
        Label {
            text: qsTr("Local IP:")
            font.bold: true
            Layout.alignment: Qt.AlignTop
        }
        Flow {
            Layout.fillWidth: true
            spacing: 16
            Label {
                visible: Network.localAddresses.length === 0
                text: qsTr("No network connection")
                opacity: 0.7
            }
            Repeater {
                model: Network.localAddresses
                delegate: RowLayout {
                    id: localEntry
                    required property var modelData
                    spacing: 4
                    Label {
                        text: localEntry.modelData.address + card.portSuffix
                        font.family: "Consolas"
                        font.pixelSize: 16
                    }
                    Label {
                        text: "(" + localEntry.modelData.interfaceName + ")"
                        opacity: 0.6
                    }
                    ToolButton {
                        text: "⎘"
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Copy")
                        onClicked: Network.copyToClipboard(localEntry.modelData.address + card.portSuffix)
                    }
                }
            }
        }
        ToolButton {
            text: "↻"
            font.pixelSize: 16
            Layout.alignment: Qt.AlignTop
            enabled: Network.externalState !== Network.Checking
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Refresh")
            onClicked: Network.refresh()
        }

        // --- External ----------------------------------------------------------
        Label {
            text: qsTr("External IP:")
            font.bold: true
            Layout.alignment: Qt.AlignTop
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.columnSpan: 2
            spacing: 2

            RowLayout {
                spacing: 6
                BusyIndicator {
                    running: Network.externalState === Network.Checking
                    visible: running
                    implicitWidth: 22
                    implicitHeight: 22
                }
                Label {
                    visible: Network.externalState === Network.Known
                    text: Network.externalAddress + card.portSuffix
                    font.family: "Consolas"
                    font.pixelSize: 16
                }
                Label {
                    visible: Network.externalState === Network.Known
                    opacity: 0.6
                    text: Network.externalSource === Network.Router ? qsTr("(from the router)")
                                                                     : qsTr("(from the internet)")
                }
                ToolButton {
                    visible: Network.externalState === Network.Known
                    text: "⎘"
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Copy")
                    onClicked: Network.copyToClipboard(Network.externalAddress + card.portSuffix)
                }
                Label {
                    visible: Network.externalState === Network.Checking
                    text: qsTr("Asking the router...")
                    opacity: 0.7
                }
                Label {
                    visible: Network.externalState === Network.Unavailable
                    text: qsTr("The router did not tell (UPnP is off or unsupported).")
                    opacity: 0.7
                }
                Button {
                    visible: Network.externalState === Network.Unavailable
                             || (Network.externalState === Network.Known && Network.externalSource === Network.Router
                                 && Network.behindCgnat)
                    text: qsTr("Find out via the internet")
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Sends one request to api.ipify.org, which replies with your public IP address.")
                    onClicked: Network.lookupViaInternet()
                }
            }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                opacity: 0.7
                font.pixelSize: 12
                text: Network.behindCgnat
                      ? qsTr("The router's own address is not public: your provider shares one IP between customers (CGNAT). Connections from the internet cannot reach this computer even with port forwarding; use a VPN such as Tailscale or ZeroTier instead.")
                      : qsTr("To connect from outside this network: forward TCP port %1 on the router to %2, and turn off \"Accept connections only from the local network\".")
                            .arg(Host.port > 0 ? Host.port : 45455)
                            .arg(Network.localAddresses.length > 0 ? Network.localAddresses[0].address : "?")
            }
        }
    }
}
