import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Exactly what the last crash report held (#18), as it was sent.
AppPopup {
    id: popup
    objectName: "reportShown"
    widest: 720
    tallest: 600

    property string held: ""

    function show() {
        held = reportsDesk.lastReport()
        open()
        done.forceActiveFocus()
    }

    DialogBody {
        Label { text: qsTr("The last report"); font.pixelSize: 16; font.bold: true }
        Label {
            objectName: "reportShownNone"
            visible: popup.held === ""
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("No report has been sent from this computer.")
        }
        TextEdit {
            objectName: "reportShownText"
            visible: popup.held !== ""
            Layout.fillWidth: true
            text: popup.held
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.WrapAnywhere
            readOnly: true
            selectByMouse: true
            // As it was sent, which is not a language to be mirrored.
            horizontalAlignment: TextEdit.AlignLeft
            color: theme.foreground
            selectionColor: theme.colors.selection
            font.family: "monospace"
            font.pixelSize: 12
        }
        actions: [
            AppButton {
                id: done
                objectName: "reportShownDone"
                text: qsTr("Done")
                primary: true
                onClicked: popup.close()
            }
        ]
    }
}
