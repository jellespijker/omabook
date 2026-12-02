import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One paper copy of a book (#395): what sets it apart, typed when it is added
// or changed, and the way to remove it. All of it may be left empty; nothing
// is written until Save.
AppPopup {
    id: dialog
    objectName: "copyEditor"
    widest: 520
    // Clicking outside would throw typed changes away; only Escape and Cancel close it.
    closePolicy: Popup.CloseOnEscape
    property var bookId: 0
    // The copy being changed; 0 while one is being added.
    property var copyId: 0
    property string copyName: ""
    // Why the last Save or Remove did nothing, in the window's words.
    property string problem: ""
    readonly property var texts: ({ isbn: isbn, edition: edition, year: year, publisher: publisher, note: note })

    // `copy` as CopyDesk.of lists one, or nothing for a new copy of the book.
    function show(book, copy) {
        bookId = book
        copyId = copy ? copy.id : 0
        copyName = copy ? copy.name : ""
        problem = ""
        for (const key in texts)
            texts[key].text = copy ? (key === "year" ? (copy.year > 0 ? String(copy.year) : "") : copy[key]) : ""
        open()
        edition.forceActiveFocus()
    }
    function typed() {
        const details = {}
        for (const key in texts)
            details[key] = texts[key].text
        return details
    }
    function save() {
        problem = copyId > 0 ? backend.copies.change(copyId, typed()) : backend.copies.add(bookId, typed())
        if (problem === "")
            close()
    }
    function remove() {
        problem = backend.copies.remove(copyId)
        if (problem === "")
            close()
    }

    Shortcut { sequence: "Ctrl+S"; enabled: dialog.opened; onActivated: dialog.save() }
    Shortcut { sequence: "Ctrl+Return"; enabled: dialog.opened; onActivated: dialog.save() }

    // A Material text field floats its placeholder as its label.
    component Field: TextField {
        Layout.fillWidth: true
        Material.roundedScale: theme.radius
        Accessible.name: placeholderText
        onAccepted: dialog.save()
        onTextEdited: dialog.problem = ""
    }

    DialogBody {
        Label {
            objectName: "copyHeading"
            Layout.fillWidth: true
            // "Paper copy: 6th"
            text: dialog.copyId > 0 ? qsTr("Paper copy: %1").arg(dialog.copyName) : qsTr("A paper copy")
            textFormat: Text.PlainText
            font.pixelSize: 18
            font.bold: true
            wrapMode: Text.Wrap
        }
        Label {
            Layout.fillWidth: true
            text: qsTr("What sets this copy apart from another of the same book. Leave empty what you don't know: the copy is called by its edition, or else its note.")
            color: theme.colors.muted
            wrapMode: Text.Wrap
        }
        Field { id: edition; objectName: "copyEdition"; placeholderText: qsTr("Edition (6th, Folio Society)") }
        Field { id: note; objectName: "copyNote"; placeholderText: qsTr("Note (signed, grandfather's)") }
        Field { id: isbn; objectName: "copyIsbn"; placeholderText: qsTr("ISBN of this copy"); inputMethodHints: Qt.ImhPreferNumbers }
        Field { id: publisher; objectName: "copyPublisher"; placeholderText: qsTr("Publisher of this edition") }
        Field { id: year; objectName: "copyYear"; placeholderText: qsTr("Year of this edition"); inputMethodHints: Qt.ImhDigitsOnly }
        noted: dialog.problem !== ""
        notes: [
            Label {
                objectName: "copyProblem"
                visible: dialog.problem !== ""
                Layout.fillWidth: true
                text: dialog.problem
                color: theme.colors.orange
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
        ]
        actions: [
            AppButton {
                objectName: "copyRemove"
                visible: dialog.copyId > 0
                text: qsTr("Remove This Copy")
                onClicked: dialog.remove()
            },
            AppButton { text: qsTr("Cancel"); onClicked: dialog.close() },
            AppButton { objectName: "copySave"; text: qsTr("Save"); primary: true; onClicked: dialog.save() }
        ]
    }
}
