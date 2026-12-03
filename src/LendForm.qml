import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Lending a paper copy of a book (#376): who borrows it, completed from the
// names lent to before; the day, today unless another is said; where it was
// handed over; the day it is due back, when there is one; and which copy,
// only when more than one is at home. A form and nothing around it, so that
// wherever a book is shown it can be lent from: a dialog holds it here
// (LendDialog.qml). The rules are the loans module's (backend.lending).
ColumnLayout {
    id: form
    spacing: 12
    property var bookId: 0
    // The book's copies at home, in the order they were added, each named as
    // it is in the book: "Copy 2" for its second.
    property var home: []
    // Why the last lend was refused, in the window's words.
    property string problem: ""
    readonly property bool ready: borrower.editText.trim() !== "" && backend.lending.isDay(day.text)
                                  && (due.text.trim() === "" || backend.lending.isDay(due.text)) && home.length > 0

    // Empty, for a book, on today; on the copy given, when it is at home.
    function reset(id, chosen) {
        bookId = id
        const copies = backend.lending.copies(id)
        const found = []
        for (let at = 0; at < copies.length; ++at)
            if (copies[at].home)
                found.push({copy: copies[at].copy, name: qsTr("Copy %1").arg(Number(at + 1).toLocaleString(Qt.locale(), 'f', 0))})
        home = found
        copy.currentIndex = Math.max(0, found.findIndex(one => one.copy === chosen))
        borrower.model = backend.lending.borrowers()
        borrower.currentIndex = -1
        borrower.editText = ""
        day.text = backend.lending.today
        where.text = ""
        due.text = ""
        problem = ""
        borrower.forceActiveFocus()
    }
    // Lends the copy chosen; whether it was.
    function lend() {
        if (!ready)
            return false
        const chosen = home[Math.max(0, copy.currentIndex)]
        problem = backend.lending.lend(chosen.copy, borrower.editText, day.text, where.text, due.text)
        return problem === ""
    }

    ComboBox {
        id: copy
        objectName: "lendCopy"
        Layout.fillWidth: true
        visible: form.home.length > 1
        model: form.home.map(one => one.name)
        Material.roundedScale: theme.radius
        Accessible.name: qsTr("Which copy")
    }
    // A Material field floats its placeholder as its label; a name typed is
    // taken as it is, one chosen from those lent to before as it was written.
    ComboBox {
        id: borrower
        objectName: "lendBorrower"
        Layout.fillWidth: true
        editable: true
        Material.roundedScale: theme.radius
        Accessible.name: qsTr("Lent to")
        Label {
            visible: borrower.editText === "" && !borrower.activeFocus
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Lent to")
            color: theme.colors.muted
        }
    }
    // The short fields stand in pairs, and one under the other where the window is too narrow for two.
    GridLayout {
        Layout.fillWidth: true
        columns: win.compact ? 1 : 2
        columnSpacing: 12
        rowSpacing: 12
        TextField {
            id: day
            objectName: "lendDay"
            Layout.fillWidth: true
            placeholderText: qsTr("Lent on (2026-03-01)")
            Material.roundedScale: theme.radius
        }
        TextField {
            id: due
            objectName: "lendDue"
            Layout.fillWidth: true
            placeholderText: qsTr("Due back on, if it is")
            Material.roundedScale: theme.radius
        }
    }
    TextField {
        id: where
        objectName: "lendWhere"
        Layout.fillWidth: true
        placeholderText: qsTr("Where it was handed over")
        Material.roundedScale: theme.radius
    }
    Label {
        objectName: "lendProblem"
        Layout.fillWidth: true
        visible: form.problem !== ""
        text: form.problem
        textFormat: Text.PlainText
        color: theme.colors.orange
        wrapMode: Text.Wrap
    }
}
