import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A book's library cards in its details (#377): one per paper copy it has,
// named as the lend form names it ("Copy 2" for its second), then one for
// each copy it had that is gone but was lent, so that what became of it is
// still known. A book never on paper has none, and the section is not shown.
ColumnLayout {
    id: section
    property var bookId: 0
    readonly property var cards: {
        backend.lending.revision
        backend.revision
        return bookId > 0 ? backend.lending.cards(bookId) : []
    }
    visible: cards.length > 0
    spacing: 8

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
            required property int index
            Layout.fillWidth: true
            card: modelData
            bookId: section.bookId
            name: modelData.here ? qsTr("Copy %1").arg(Number(index + 1).toLocaleString(Qt.locale(), 'f', 0))
                                 : qsTr("A copy no longer here")
        }
    }
}
