import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import UzakMasaustu

Page {
    id: page
    required property ApplicationWindow appWindow
    readonly property bool fullScreen: appWindow.visibility === Window.FullScreen

    background: Rectangle { color: "black" }

    header: ToolBar {
        visible: !page.fullScreen || revealArea.containsMouse || hoverToolbar.hovered
        HoverHandler { id: hoverToolbar }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 8

            Label {
                text: Viewer.hostName
                font.bold: true
            }
            Label {
                text: Viewer.frameSize.width > 0
                      ? qsTr("%1x%2  •  %3 fps  •  %4 Mbit/s")
                            .arg(Viewer.frameSize.width).arg(Viewer.frameSize.height)
                            .arg(Viewer.fps.toFixed(0)).arg((Viewer.bitrateKbps / 1000).toFixed(1))
                      : qsTr("Waiting for the image...")
                opacity: 0.7
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            Label {
                visible: Viewer.monitors.length > 1
                text: qsTr("Monitor:")
            }
            Repeater {
                model: Viewer.monitors.length > 1 ? Viewer.monitors : []
                delegate: ToolButton {
                    required property var modelData
                    required property int index
                    text: (index + 1) + (modelData.primary ? " ★" : "")
                    checkable: true
                    checked: index === Viewer.currentMonitor
                    focusPolicy: Qt.NoFocus
                    ToolTip.visible: hovered
                    ToolTip.text: (modelData.primary ? qsTr("Monitor %1 (primary): %2x%3")
                                                     : qsTr("Monitor %1: %2x%3"))
                                  .arg(index + 1).arg(modelData.width).arg(modelData.height)
                    onClicked: {
                        checked = Qt.binding(() => index === Viewer.currentMonitor)
                        Viewer.selectMonitor(index)
                    }
                }
            }
            CheckBox {
                id: controlBox
                text: qsTr("Control")
                checked: true
                focusPolicy: Qt.NoFocus
            }
            ToolButton {
                text: "Ctrl+Alt+Del"
                focusPolicy: Qt.NoFocus
                enabled: controlBox.checked
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Sends Ctrl+Alt+Del to the remote computer (needs its background service).")
                onClicked: Viewer.sendCtrlAltDel()
            }
            ToolButton {
                text: qsTr("Send file...")
                focusPolicy: Qt.NoFocus
                enabled: Viewer.transfers.available
                onClicked: fileDialog.open()
            }
            ToolButton {
                text: page.fullScreen ? qsTr("Exit full screen") : qsTr("Full screen")
                focusPolicy: Qt.NoFocus
                onClicked: page.fullScreen ? page.appWindow.showNormal() : page.appWindow.showFullScreen()
            }
            ToolButton {
                text: qsTr("Disconnect")
                focusPolicy: Qt.NoFocus
                onClicked: {
                    view.releaseAll()
                    Viewer.disconnectFromHost()
                }
            }
        }
    }

    RemoteView {
        id: view
        anchors.fill: parent
        session: Viewer
        controlEnabled: controlBox.checked
        focus: true
        Component.onCompleted: forceActiveFocus()
    }

    // A thin strip at the top edge reveals the toolbar in full-screen mode.
    MouseArea {
        id: revealArea
        visible: page.fullScreen
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 4
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
    }

    BusyIndicator {
        anchors.centerIn: parent
        running: Viewer.frameSize.width === 0
    }

    Rectangle {
        visible: Viewer.transfers.items.length > 0
        anchors { right: parent.right; bottom: parent.bottom; margins: 12 }
        width: 360
        height: Math.min(260, transferList.implicitHeight + 24)
        radius: 6
        color: palette.window
        opacity: 0.95
        ScrollView {
            anchors.fill: parent
            anchors.margins: 12
            TransferList {
                id: transferList
                width: 336
                transfers: Viewer.transfers
            }
        }
    }
    FileDialog {
        id: fileDialog
        title: qsTr("Choose files to send")
        fileMode: FileDialog.OpenFiles
        onAccepted: Viewer.transfers.sendFiles(selectedFiles)
    }
}
