import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A lent copy of the selected book came back (#376): on the day it is today,
// or an earlier one, typed as the desktop writes days or as 2026-03-01; which
// loan, only when more than one is open. A copy two computers each lent while
// apart has two, each taken back on its own (#411). Its spot is what it was.
// From the details, the book's menu, its library cards and the Loans view.
//
// Or, with notComingBack, it is not coming back (#407): asked the same way,
// with what follows said first, the loan is written off and the copy leaves
// the library (backend.lending.writeOff, one operation below the window).
AppPopup {
    id: dialog
    objectName: notComingBack ? "writeOffDialog" : "takeBackDialog"
    property bool notComingBack: false
    // Its parts are named after the dialog, for the tests.
    readonly property string named: notComingBack ? "writeOff" : "takeBack"
    property string bookTitle: ""
    // The book's open loans: {loan, name}, the name its copy's, and the
    // borrower's beside it where the copy has more than one.
    property var out: []
    // Whether the book has no other paper copy: written off, it stays, on the wishlist.
    property bool onlyCopy: false
    property string problem: ""
    readonly property var chosen: out[Math.max(0, which.currentIndex)] || null
    readonly property bool ready: chosen !== null && backend.lending.isDay(day.text)

    // On the loan given, when it is one of them.
    function show(id, loan) {
        bookTitle = backend.book(id).title || ""
        const copies = backend.lending.copies(id)
        const found = []
        for (const copy of copies)
            for (const open of copy.loans)
                found.push({loan: open, name: copy.loans.length > 1 ? qsTr("%1, lent to %2").arg(loanWords.copyName(copy)).arg(open.borrower)
                                                                    : loanWords.copyName(copy)})
        out = found
        onlyCopy = copies.length === 1
        which.currentIndex = Math.max(0, found.findIndex(one => one.loan.id === loan))
        day.text = backend.lending.written(backend.lending.today)
        problem = ""
        open()
        day.forceActiveFocus()
    }
    function finish() {
        if (!ready)
            return
        problem = notComingBack ? backend.lending.writeOff(chosen.loan.id, day.text)
                                : backend.lending.takeBack(chosen.loan.id, day.text)
        if (problem === "")
            close()
    }

    widest: 480
    closePolicy: Popup.CloseOnEscape
    LoanWords { id: loanWords }

    DialogBody {
        Label {
            Layout.fillWidth: true
            text: dialog.notComingBack ? qsTr("“%1” is not coming back").arg(dialog.bookTitle)
                                       : qsTr("“%1” came back").arg(dialog.bookTitle)
            textFormat: Text.PlainText
            font.pixelSize: 18
            wrapMode: Text.Wrap
        }
        ComboBox {
            id: which
            objectName: dialog.named + "Loan"
            Layout.fillWidth: true
            visible: dialog.out.length > 1
            model: dialog.out.map(one => one.name)
            Material.roundedScale: theme.radius
            Accessible.name: qsTr("Which copy")
        }
        // Who had it, since when: said here, where only the person looking sees it.
        Label {
            objectName: dialog.named + "Who"
            Layout.fillWidth: true
            visible: dialog.chosen !== null
            text: dialog.chosen ? qsTr("Lent to %1 on %2").arg(dialog.chosen.loan.borrower).arg(loanWords.day(dialog.chosen.loan.lent)) : ""
            textFormat: Text.PlainText
            color: theme.colors.muted
            wrapMode: Text.Wrap
        }
        // What writing it off does, before it is done.
        Label {
            objectName: "writeOffWhat"
            Layout.fillWidth: true
            visible: dialog.notComingBack
            text: dialog.onlyCopy ? qsTr("It is the book's only paper copy: the book stays in your library, on the wishlist.")
                                  : qsTr("The copy leaves your library; its library card stays with the book.")
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
        TextField {
            id: day
            objectName: dialog.named + "Day"
            Layout.fillWidth: true
            placeholderText: dialog.notComingBack ? qsTr("Written off on") : qsTr("Returned on")
            Material.roundedScale: theme.radius
            onAccepted: dialog.finish()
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
            AppButton { objectName: dialog.named + "Cancel"; text: qsTr("Cancel"); onClicked: dialog.close() },
            AppButton {
                objectName: dialog.named + "Confirm"
                text: dialog.notComingBack ? qsTr("Not coming back") : qsTr("Returned")
                primary: true
                enabled: dialog.ready
                onClicked: dialog.finish()
            }
        ]
    }
}
