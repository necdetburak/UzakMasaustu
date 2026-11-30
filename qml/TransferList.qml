import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import UzakMasaustu

ColumnLayout {
    id: root
    required property FileTransfer transfers
    spacing: 4
    visible: transfers.items.length > 0

    function formatSize(bytes) {
        if (bytes < 1024) return bytes + " B"
        if (bytes < 1024 * 1024) return (bytes / 1024).toFixed(1) + " KB"
        if (bytes < 1024 * 1024 * 1024) return (bytes / 1024 / 1024).toFixed(1) + " MB"
        return (bytes / 1024 / 1024 / 1024).toFixed(2) + " GB"
    }

    RowLayout {
        Layout.fillWidth: true
        Label { text: qsTr("File transfers"); font.bold: true; Layout.fillWidth: true }
        Button { text: qsTr("Open downloads"); flat: true; onClicked: root.transfers.openDownloadFolder() }
        Button { text: qsTr("Clear"); flat: true; onClicked: root.transfers.clearFinished() }
    }

    Repeater {
        model: root.transfers.items
        delegate: ColumnLayout {
            required property var modelData
            Layout.fillWidth: true
            spacing: 2
            Label {
                Layout.fillWidth: true
                elide: Text.ElideMiddle
                text: (modelData.direction === FileTransfer.Outgoing ? "↑ " : "↓ ") + modelData.name
                      + "  (" + root.formatSize(modelData.size) + ")"
            }
            ProgressBar {
                Layout.fillWidth: true
                visible: modelData.state === FileTransfer.Running || modelData.state === FileTransfer.Queued
                value: modelData.progress
            }
            Label {
                visible: modelData.state === FileTransfer.Done || modelData.state === FileTransfer.Failed
                text: modelData.state === FileTransfer.Done
                      ? (modelData.direction === FileTransfer.Outgoing ? qsTr("Sent") : qsTr("Received"))
                      : qsTr("Failed: %1").arg(modelData.error)
                color: modelData.state === FileTransfer.Failed ? "#d9534f" : palette.text
                opacity: 0.8
                font.pixelSize: 12
            }
        }
    }
}
