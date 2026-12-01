import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import UzakMasaustu

ApplicationWindow {
    id: window
    width: 1100
    height: 720
    minimumWidth: 780
    minimumHeight: 540
    visible: true
    title: Viewer.state === Viewer.Connected
           ? qsTr("%1 - Remote Desktop").arg(Viewer.hostName)
           : qsTr("Remote Desktop")

    readonly property bool inSession: Viewer.state === Viewer.Connected

    onInSessionChanged: {
        if (!inSession && window.visibility === Window.FullScreen)
            window.showNormal()
    }

    header: ToolBar {
        visible: !window.inSession
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            Label {
                text: qsTr("Remote Desktop")
                font.pixelSize: 18
                font.bold: true
                Layout.fillWidth: true
            }
            Label { text: qsTr("Language:") }
            ComboBox {
                id: languageBox
                model: [ { code: "tr", name: "Türkçe" }, { code: "en", name: "English" } ]
                textRole: "name"
                valueRole: "code"
                implicitContentWidthPolicy: ComboBox.WidestText
                Component.onCompleted: currentIndex = indexOfValue(Language.current)
                onActivated: Language.current = currentValue
            }
        }
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: window.inSession ? 1 : 0

        ScrollView {
            id: home
            contentWidth: availableWidth
            clip: true

            GridLayout {
                width: home.availableWidth
                columns: width > 900 ? 2 : 1
                columnSpacing: 16
                rowSpacing: 16

                AddressCard {
                    Layout.columnSpan: parent.columns
                    Layout.fillWidth: true
                    Layout.topMargin: 16
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                }

                HostPanel {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    Layout.margins: 16
                    Layout.topMargin: 0
                    Layout.rightMargin: parent.columns === 2 ? 0 : 16
                }
                ConnectPanel {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    Layout.margins: 16
                    Layout.topMargin: 0
                    Layout.leftMargin: parent.columns === 2 ? 0 : 16
                }
            }
        }

        SessionPage {
            appWindow: window
        }
    }

    PinDialog {
        anchors.centerIn: Overlay.overlay
    }
}
