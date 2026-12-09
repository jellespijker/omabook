import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A book's paper copies, in its details (#395): each by what it is called,
// with what else is known of it, and where single copies are added, changed
// and removed. A book with no copy has only the way to add its first.
ColumnLayout {
    id: section
    property var bookId: 0
    // The row a copy is shown in: a CopyRow, or one of a feature built on
    // copies that shows more of each (CopyRow says how).
    property Component row: CopyRow {}
    readonly property var copies: {
        backend.revision
        return bookId > 0 ? backend.copies.of(bookId) : []
    }
    visible: bookId > 0
    spacing: 4

    Label {
        objectName: "copiesTitle"
        Layout.fillWidth: true
        Layout.topMargin: 6
        visible: section.copies.length > 0
        // "Paper copies" over the list; a book with one copy has "Paper copy".
        text: qsTr("%Ln paper copies", "", section.copies.length)
        color: theme.colors.muted
        font.pixelSize: 12
        wrapMode: Text.Wrap
    }
    Repeater {
        model: section.copies
        Loader {
            id: slot
            required property var modelData
            required property int index
            objectName: "copyRow-" + index
            Layout.fillWidth: true
            sourceComponent: section.row
            onLoaded: {
                item.changeAsked.connect(() => win.editCopy(section.bookId, slot.modelData))
                item.whereAsked.connect(() => copyActions.showWhere(slot.modelData))
            }
            Binding { target: slot.item; property: "copy"; value: slot.modelData }
        }
    }
    // In a Flow, and wrapping its caption, so that a long one ("Weiteres
    // Exemplar hinzufügen") in a narrow pane takes two lines rather than
    // making the whole column wider than the pane (#417).
    Flow {
        Layout.fillWidth: true
        AppButton {
            objectName: "copyAdd"
            runs: "library.copy_add"
            wraps: true
            width: Math.min(implicitWidth, parent.width)
            text: section.copies.length > 0 ? qsTr("Add Another Copy") : qsTr("Add a Paper Copy")
            onClicked: win.editCopy(section.bookId, null)
        }
    }
}
