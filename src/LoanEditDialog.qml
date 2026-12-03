import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Putting a loan right afterwards, or taking one entered by mistake out of
// the history (#411, stories 19 and 20): who borrowed it, the day it was lent,
// where it was handed over and the day it is due back, typed as the desktop
// writes days or as 2026-03-01. From a row of a library card and a line of the
// Loans view. The rules are the loans module's (backend.lending.correct, remove).
AppPopup {
    id: dialog
    objectName: "loanEditDialog"
    property string loanId: ""
    property string bookTitle: ""
    property string problem: ""
    // Asked before a loan is taken out of the history.
    property bool removing: false
    readonly property bool ready: borrower.editText.trim() !== "" && backend.lending.isDay(lent.text)
                                  && (due.text.trim() === "" || backend.lending.isDay(due.text))

    function show(id) {
        const loan = backend.lending.loan(id)
        if (!loan.id)
            return
        loanId = loan.id
        bookTitle = loan.book > 0 ? backend.book(loan.book).title || "" : ""
        borrower.model = backend.lending.borrowers()
        borrower.currentIndex = -1
        borrower.editText = loan.borrower
        lent.text = backend.lending.written(loan.lent)
        where.text = loan.note
        due.text = loan.due ? backend.lending.written(loan.due) : ""
        problem = ""
        removing = false
        open()
        borrower.forceActiveFocus()
    }
    function save() {
        if (!ready)
            return
        problem = backend.lending.correct(loanId, borrower.editText, lent.text, where.text, due.text)
        if (problem === "")
            close()
    }
    function remove() {
        problem = backend.lending.remove(loanId)
        if (problem === "")
            close()
    }

    widest: 520
    closePolicy: Popup.CloseOnEscape

    DialogBody {
        Label {
            Layout.fillWidth: true
            text: dialog.bookTitle !== "" ? qsTr("The loan of “%1”").arg(dialog.bookTitle) : qsTr("The loan")
            textFormat: Text.PlainText
            font.pixelSize: 18
            wrapMode: Text.Wrap
        }
        ComboBox {
            id: borrower
            objectName: "loanEditBorrower"
            Layout.fillWidth: true
            editable: true
            enabled: !dialog.removing
            Material.roundedScale: theme.radius
            Accessible.name: qsTr("Lent to")
        }
        // The short fields stand in pairs, and one under the other where the window is too narrow for two.
        GridLayout {
            Layout.fillWidth: true
            columns: win.compact ? 1 : 2
            columnSpacing: 12
            rowSpacing: 12
            enabled: !dialog.removing
            TextField {
                id: lent
                objectName: "loanEditLent"
                Layout.fillWidth: true
                placeholderText: qsTr("Lent on")
                Material.roundedScale: theme.radius
            }
            TextField {
                id: due
                objectName: "loanEditDue"
                Layout.fillWidth: true
                placeholderText: qsTr("Due back on, if it is")
                Material.roundedScale: theme.radius
            }
        }
        TextField {
            id: where
            objectName: "loanEditWhere"
            Layout.fillWidth: true
            enabled: !dialog.removing
            placeholderText: qsTr("Where it was handed over")
            Material.roundedScale: theme.radius
            onAccepted: dialog.save()
        }
        Label {
            objectName: "loanEditAsk"
            Layout.fillWidth: true
            visible: dialog.removing
            text: qsTr("Take this loan out of the history, as if it was never made? A copy that came back is marked Returned instead.")
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
        Label {
            objectName: "loanEditProblem"
            Layout.fillWidth: true
            visible: dialog.problem !== ""
            text: dialog.problem
            textFormat: Text.PlainText
            color: theme.colors.orange
            wrapMode: Text.Wrap
        }
        actions: [
            AppButton {
                objectName: "loanEditRemove"
                visible: !dialog.removing
                text: qsTr("Remove…")
                onClicked: dialog.removing = true
            },
            AppButton {
                text: qsTr("Cancel")
                onClicked: {
                    if (dialog.removing)
                        dialog.removing = false
                    else
                        dialog.close()
                }
            },
            AppButton {
                objectName: "loanEditRemoveConfirm"
                visible: dialog.removing
                text: qsTr("Remove")
                primary: true
                onClicked: dialog.remove()
            },
            AppButton {
                objectName: "loanEditConfirm"
                visible: !dialog.removing
                text: qsTr("Save")
                primary: true
                enabled: dialog.ready
                onClicked: dialog.save()
            }
        ]
    }
}
