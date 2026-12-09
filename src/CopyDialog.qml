import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One paper copy of a book (#395): what sets it apart, typed when it is added
// or changed, the spot it stands in, chosen or added here (#396), and the way
// to remove it. All of it may be left empty; nothing of the copy is written
// until Save. A spot added here is there at once, for every copy, and so is
// one renamed, moved or removed in the spots it opens (SpotsDialog, #397).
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
    // The spots offered, "In no spot" first: each its "id" and "path".
    property var spotChoices: []

    // `copy` as CopyDesk.of lists one, or nothing for a new copy of the book.
    function show(book, copy) {
        bookId = book
        copyId = copy ? copy.id : 0
        copyName = copy ? copy.name : ""
        problem = ""
        for (const key in texts)
            texts[key].text = copy ? (key === "year" ? (copy.year > 0 ? String(copy.year) : "") : copy[key]) : ""
        offerSpots(copy ? copy.spot : "")
        newSpot.text = ""
        open()
        edition.forceActiveFocus()
    }
    function typed() {
        const details = {}
        for (const key in texts)
            details[key] = texts[key].text
        details.spot = spot.currentValue || ""
        return details
    }
    // The spots there are, with `chosen` (an id) chosen.
    function offerSpots(chosen) {
        spotChoices = [{ id: "", path: qsTr("In no spot") }].concat(backend.copies.spots())
        spot.currentIndex = Math.max(0, spot.indexOfValue(chosen))
    }
    // The spot typed in the field, added inside the one chosen, and chosen.
    function addSpot() {
        const made = backend.copies.addSpot(newSpot.text, spot.currentValue || "")
        if (made.problem) {
            problem = made.problem
            return
        }
        offerSpots(made.id)
        newSpot.text = ""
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

    Shortcut { sequence: "Ctrl+S"; enabled: dialog.opened && !spots.opened; onActivated: dialog.save() }
    Shortcut { sequence: "Ctrl+Return"; enabled: dialog.opened && !spots.opened; onActivated: dialog.save() }

    // The spots put right, over this dialog; on its return the spots are
    // offered again, with the one chosen, or where it stands now it was removed.
    SpotsDialog {
        id: spots
        onAboutToHide: dialog.offerSpots(backend.copies.standing(spot.currentValue || ""))
    }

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
            text: qsTr("What sets this copy apart from another of the same book, and where it stands. Leave empty what you don't know: the copy is called by its edition, or else its note, or else its spot.")
            color: theme.colors.muted
            wrapMode: Text.Wrap
        }
        Field { id: edition; objectName: "copyEdition"; placeholderText: qsTr("Edition (6th, Folio Society)") }
        Field { id: note; objectName: "copyNote"; placeholderText: qsTr("Note (signed, grandfather's)") }
        Field { id: isbn; objectName: "copyIsbn"; placeholderText: qsTr("ISBN of this copy"); inputMethodHints: Qt.ImhPreferNumbers }
        Field { id: publisher; objectName: "copyPublisher"; placeholderText: qsTr("Publisher of this edition") }
        Field { id: year; objectName: "copyYear"; placeholderText: qsTr("Year of this edition"); inputMethodHints: Qt.ImhDigitsOnly }
        Label {
            Layout.fillWidth: true
            Layout.topMargin: 6
            text: qsTr("Where it stands")
            color: theme.colors.muted
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        ComboBox {
            id: spot
            objectName: "copySpotChoice"
            Layout.fillWidth: true
            Material.roundedScale: theme.radius
            model: dialog.spotChoices
            textRole: "path"
            valueRole: "id"
            Accessible.name: qsTr("Where it stands")
            onActivated: dialog.problem = ""
        }
        // A spot that isn't there yet: a name inside the one chosen, or a path from the top ("Study > Left cabinet").
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            TextField {
                id: newSpot
                objectName: "copyNewSpot"
                Layout.fillWidth: true
                Material.roundedScale: theme.radius
                // "New spot in Study › Left cabinet"
                placeholderText: spot.currentIndex > 0 ? qsTr("New spot in %1").arg(spot.currentText) : qsTr("New spot (Study > Left cabinet)")
                Accessible.name: placeholderText
                onAccepted: dialog.addSpot()
                onTextEdited: dialog.problem = ""
            }
            AppButton {
                objectName: "copyAddSpot"
                text: qsTr("Add Spot")
                enabled: newSpot.text.trim() !== ""
                onClicked: dialog.addSpot()
            }
        }
        AppButton {
            objectName: "copyChangeSpots"
            text: qsTr("Rename, Move or Remove Spots…")
            wraps: true
            Layout.maximumWidth: parent.width
            visible: dialog.spotChoices.length > 1
            onClicked: spots.show(spot.currentValue || "")
        }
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
