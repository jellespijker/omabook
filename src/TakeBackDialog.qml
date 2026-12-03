import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A lent copy of the selected book came back (#376): on the day it is today,
// or an earlier one, typed as the desktop writes days or as 2026-03-01; which
// loan, only when more than one is open. A copy two computers each lent while
// apart has two, each taken back on its own (#411). Its spot is what it was.
// From the details, the book's menu, its library cards and the Loans view.
AppPopup {
    id: dialog
    objectName: "takeBackDialog"
    property string bookTitle: ""
    // The book's open loans: {loan, name}, the name its copy's, and the
    // borrower's beside it where the copy has more than one.
    property var out: []
    property string problem: ""
    readonly property var chosen: out[Math.max(0, which.currentIndex)] || null
    readonly property bool ready: chosen !== null && backend.lending.isDay(day.text)

    // On the loan given, when it is one of them.
    function show(id, loan) {
        bookTitle = backend.book(id).title || ""
        const found = []
        for (const copy of backend.lending.copies(id))
            for (const open of copy.loans)
                found.push({loan: open, name: copy.loans.length > 1 ? qsTr("%1, lent to %2").arg(loanWords.copyName(copy)).arg(open.borrower)
                                                                    : loanWords.copyName(copy)})
        out = found
        which.currentIndex = Math.max(0, found.findIndex(one => one.loan.id === loan))
        day.text = backend.lending.written(backend.lending.today)
        problem = ""
        open()
        day.forceActiveFocus()
    }
    function takeBack() {
        if (!ready)
            return
        problem = backend.lending.takeBack(chosen.loan.id, day.text)
        if (problem === "")
            close()
    }

    widest: 480
    closePolicy: Popup.CloseOnEscape
    LoanWords { id: loanWords }

    DialogBody {
        Label {
            Layout.fillWidth: true
            text: qsTr("“%1” came back").arg(dialog.bookTitle)
            textFormat: Text.PlainText
            font.pixelSize: 18
            wrapMode: Text.Wrap
        }
        ComboBox {
            id: which
            objectName: "takeBackLoan"
            Layout.fillWidth: true
            visible: dialog.out.length > 1
            model: dialog.out.map(one => one.name)
            Material.roundedScale: theme.radius
            Accessible.name: qsTr("Which copy")
        }
        // Who had it, since when: said here, where only the person looking sees it.
        Label {
            objectName: "takeBackWho"
            Layout.fillWidth: true
            visible: dialog.chosen !== null
            text: dialog.chosen ? qsTr("Lent to %1 on %2").arg(dialog.chosen.loan.borrower).arg(loanWords.day(dialog.chosen.loan.lent)) : ""
            textFormat: Text.PlainText
            color: theme.colors.muted
            wrapMode: Text.Wrap
        }
        TextField {
            id: day
            objectName: "takeBackDay"
            Layout.fillWidth: true
            placeholderText: qsTr("Returned on")
            Material.roundedScale: theme.radius
            onAccepted: dialog.takeBack()
        }
        Label {
            Layout.fillWidth: true
            visible: dialog.problem !== ""
            text: dialog.problem
            textFormat: Text.PlainText
            color: theme.colors.orange
            wrapMode: Text.Wrap
        }
        actions: [
            AppButton { text: qsTr("Cancel"); onClicked: dialog.close() },
            AppButton {
                objectName: "takeBackConfirm"
                text: qsTr("Returned")
                primary: true
                enabled: dialog.ready
                onClicked: dialog.takeBack()
            }
        ]
    }
}
