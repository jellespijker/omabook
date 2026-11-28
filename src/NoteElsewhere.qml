import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A margin note changed or removed elsewhere (a sync, an agent over MCP)
// while it was being changed here (#249). Nothing is written over it, and
// what was typed isn't dropped: both are shown, to keep the one or the other,
// and of a note that is gone the words are there to copy.
AppPopup {
    id: sheet
    objectName: "noteElsewhere"
    widest: 480
    // A click beside it would throw the typed words away.
    closePolicy: Popup.CloseOnEscape
    // The open book's notes (MarginNotes).
    property var notes: null
    property var noteId: 0
    // The note as it is now, and whether it is gone.
    property string theirs: ""
    property bool gone: false

    // A note's words as the library has them now; null when it isn't there.
    function stored(id) {
        notes.refresh()
        const found = notes.notes.concat(notes.lost).find(note => note.id === id)
        return found ? found.note : null
    }
    // Done changing a note, from the words `opened` to `words`: written, unless
    // someone else did something to it meanwhile.
    function save(id, words, opened) {
        if (!reader.open) return
        const now = stored(id)
        if (now !== null && (now === opened || now === words.trim())) {
            write(id, words)
            return
        }
        noteId = id
        mine.text = words
        gone = now === null
        theirs = now || ""
        open()
        Qt.callLater(() => mine.forceActiveFocus())
    }
    // Asked to keep what was typed: over what was shown, not over a later change.
    function keepMine() {
        const now = stored(noteId)
        if (now !== theirs) {
            gone = now === null
            theirs = now || ""
            return
        }
        write(noteId, mine.text)
        close()
    }
    function write(id, words) {
        if (notes.change(id, words) && words.trim() === "") backend.say(qsTr("Margin note removed"))
    }

    DialogBody {
        Label {
            objectName: "noteElsewhereWhy"
            Layout.fillWidth: true
            text: sheet.gone ? qsTr("This note was removed meanwhile, so it can't be saved.")
                             : qsTr("This note was changed elsewhere meanwhile. Save to keep what you entered.")
            color: theme.colors.orange
            wrapMode: Text.Wrap
        }
        Label {
            objectName: "noteElsewhereTheirs"
            visible: !sheet.gone
            Layout.fillWidth: true
            text: sheet.theirs
            textFormat: Text.PlainText
            color: theme.colors.muted
            wrapMode: Text.Wrap
        }
        TextArea {
            id: mine
            objectName: "noteElsewhereMine"
            Layout.fillWidth: true
            readOnly: sheet.gone
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.Wrap
            selectByMouse: true
            Material.roundedScale: theme.radius
        }
        actions: [
            AppButton {
                objectName: "noteElsewhereCopy"
                visible: sheet.gone
                text: qsTr("Copy")
                onClicked: {
                    mine.selectAll()
                    mine.copy()
                    mine.deselect()
                }
            },
            AppButton { objectName: "noteElsewhereClose"; visible: sheet.gone; text: qsTr("Close"); onClicked: sheet.close() },
            AppButton { objectName: "noteElsewhereTakeTheirs"; visible: !sheet.gone; text: qsTr("Take the Other Changes"); onClicked: sheet.close() },
            AppButton { objectName: "noteElsewhereSave"; visible: !sheet.gone; primary: true; text: qsTr("Save"); onClicked: sheet.keepMine() }
        ]
    }
}
