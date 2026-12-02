import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The library cards (#377) of the paper copies a book had that are gone but
// were lent, in its details, so that what became of each is still known. The
// card of a copy it has is in that copy's row of the copies (#395). A book
// with no such copy has none, and the section is not shown.
ColumnLayout {
    id: section
    property var bookId: 0
    readonly property var cards: {
        backend.lending.revision
        backend.revision
        return bookId > 0 ? backend.lending.cards(bookId).filter(card => !card.here) : []
    }
    visible: cards.length > 0
    spacing: 8
    LoanWords { id: loanWords }

    Label {
        Layout.fillWidth: true
        text: qsTr("Library cards")
        color: theme.colors.muted
        font.pixelSize: 12
    }
    Repeater {
        model: section.cards
        LibraryCard {
            required property var modelData
            Layout.fillWidth: true
            card: modelData
            bookId: section.bookId
            name: loanWords.copyName(modelData)
        }
    }
}
