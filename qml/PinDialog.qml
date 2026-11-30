import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import UzakMasaustu

Dialog {
    id: dialog
    modal: true
    title: qsTr("Enter PIN or password")
    closePolicy: Popup.CloseOnEscape
    standardButtons: Dialog.Ok | Dialog.Cancel
    width: 420

    Connections {
        target: Viewer
        function onStateChanged() {
            if (Viewer.state === Viewer.AwaitingPin)
                dialog.open()
            else
                dialog.close()
        }
    }

    onOpened: {
        pinField.text = ""
        pinField.forceActiveFocus()
    }
    onAccepted: Viewer.submitPin(pinField.text)
    onRejected: {
        if (Viewer.state === Viewer.AwaitingPin)
            Viewer.disconnectFromHost()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        Label {
            text: qsTr("Enter the PIN shown on <b>%1</b>, or its permanent password.").arg(Viewer.hostName)
            textFormat: Text.StyledText
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        TextField {
            id: pinField
            Layout.fillWidth: true
            placeholderText: "123 456"
            // PINs stay readable; anything else is treated as a password.
            echoMode: /^[0-9 ]*$/.test(text) ? TextInput.Normal : TextInput.Password
            font.pixelSize: 22
            font.family: "Consolas"
            onAccepted: dialog.accept()
        }

        Label {
            visible: Viewer.errorString.length > 0
            text: Viewer.errorString
            color: "#d9534f"
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        Label {
            text: qsTr("Security code: <b>%1</b>").arg(Viewer.fingerprint)
            textFormat: Text.StyledText
            Layout.topMargin: 6
        }
        Label {
            text: qsTr("Check that the remote screen shows the same security code. If it differs, someone may be intercepting the connection: cancel.")
            wrapMode: Text.Wrap
            opacity: 0.75
            font.pixelSize: 12
            Layout.fillWidth: true
        }
    }
}
