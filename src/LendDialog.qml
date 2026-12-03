import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Lending a paper copy of the selected book (#376), from the details and the
// book's menu: the form (LendForm.qml) with the book's title above it.
AppPopup {
    id: dialog
    objectName: "lendDialog"
    property string bookTitle: ""
    function show(id, copy) {
        bookTitle = backend.book(id).title || ""
        open()
        form.reset(id, copy)
    }

    widest: 520
    closePolicy: Popup.CloseOnEscape

    DialogBody {
        Label {
            Layout.fillWidth: true
            text: qsTr("Lend “%1”").arg(dialog.bookTitle)
            textFormat: Text.PlainText
            font.pixelSize: 18
            wrapMode: Text.Wrap
        }
        LendForm {
            id: form
            Layout.fillWidth: true
        }
        actions: [
            AppButton { text: qsTr("Cancel"); onClicked: dialog.close() },
            AppButton {
                objectName: "lendConfirm"
                text: qsTr("Lend")
                primary: true
                enabled: form.ready
                onClicked: if (form.lend()) dialog.close()
            }
        ]
    }
}
