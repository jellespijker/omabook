import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A lent copy of the selected book came back (#376): on the day it is today,
// or an earlier one; which copy, only when more than one is out. Its spot is
// what it was. From the details and the book's menu.
AppPopup {
    id: dialog
    objectName: "takeBackDialog"
    property string bookTitle: ""
    // The book's copies that are out: {loan, name}, the name as LendForm gives it.
    property var out: []
    property string problem: ""
    readonly property var chosen: out[Math.max(0, which.currentIndex)] || null
    readonly property bool ready: chosen !== null && backend.lending.isDay(day.text)

    // On the loan given, when it is one of them.
    function show(id, loan) {
        bookTitle = backend.book(id).title || ""
        const copies = backend.lending.copies(id)
        const found = []
        for (let at = 0; at < copies.length; ++at)
            if (!copies[at].home)
                found.push({loan: copies[at].loan, name: qsTr("Copy %1").arg(Number(at + 1).toLocaleString(Qt.locale(), 'f', 0))})
        out = found
        which.currentIndex = Math.max(0, found.findIndex(one => one.loan.id === loan))
        day.text = backend.lending.today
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
            placeholderText: qsTr("Returned on (2026-03-01)")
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
