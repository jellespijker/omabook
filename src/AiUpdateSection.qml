import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What a book would gain from newer AI features, and the way to it (#318):
// in the book's details and above its graph. Nothing for a book that is up
// to date.
ColumnLayout {
    id: section
    property var bookId: 0
    // Without the list of what it gains, where there is little room.
    property bool brief: false
    readonly property var gains: {
        if (bookId <= 0) return []
        backend.aiUpdates.revision
        return backend.aiUpdates.gains(bookId)
    }
    visible: gains.length > 0
    spacing: 4

    Repeater {
        model: section.brief ? [] : section.gains
        Label {
            required property string modelData
            objectName: "aiUpdateWould"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 12
            color: theme.colors.muted
            textFormat: Text.PlainText
            text: "• " + modelData
        }
    }
    AppButton {
        objectName: "aiUpdateBook"
        text: qsTr("Update with Newer AI…")
        onClicked: win.showAiUpdate(section.bookId)
    }
}
