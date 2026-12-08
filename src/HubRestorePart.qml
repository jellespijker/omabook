import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A book put back on a hub as one of its snapshots holds it (#329), from a
// linked computer: a library's snapshots, what changed since the one chosen,
// and a book of those, put back after the same question as on this computer.
// The hub takes a moment snapshot first, to undo it with.
ColumnLayout {
    id: part
    property var hub: null
    property bool busy: false
    readonly property var listed: hub && hub.backupSnapshots ? hub.backupSnapshots : null
    readonly property var diff: hub && hub.backupDiff ? hub.backupDiff : null
    readonly property var libraries: hub && hub.libraries ? hub.libraries.map(library => library.name) : []
    // The book whose putting back waits for a yes.
    property var putting: null

    spacing: 6

    function begin() {
        putting = null
    }

    Label {
        Layout.fillWidth: true
        font.bold: true
        text: qsTr("Put a book back")
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        ComboBox {
            id: library
            objectName: "hubRestoreLibrary"
            Layout.fillWidth: true
            model: part.libraries
            Accessible.name: qsTr("Library")
        }
        AppButton {
            objectName: "hubRestoreList"
            enabled: !part.busy && library.currentText !== ""
            text: qsTr("Show Snapshots")
            onClicked: hubsDesk.listSnapshots(part.hub.host, library.currentText)
        }
    }
    Repeater {
        model: part.listed ? part.listed.snapshots.slice().reverse() : []
        delegate: AppButton {
            required property var modelData
            objectName: "hubRestoreSnapshot"
            Layout.fillWidth: true
            enabled: !part.busy
            highlighted: part.diff !== null && part.diff.snapshot === modelData.id
            text: qsTr("%1 (%2)").arg(new Date(modelData.time).toLocaleString(Qt.locale(), Locale.ShortFormat)).arg(modelData.kind)
            onClicked: {
                part.putting = null
                hubsDesk.compareSnapshot(part.hub.host, part.listed.library, modelData.id)
            }
        }
    }
    Label {
        Layout.fillWidth: true
        visible: part.diff !== null && part.diff.books.length === 0
        wrapMode: Text.Wrap
        color: theme.colors.muted
        text: qsTr("No book changed since that snapshot.")
    }
    Repeater {
        model: part.diff ? part.diff.books : []
        delegate: RowLayout {
            required property var modelData
            Layout.fillWidth: true
            spacing: 8
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                color: part.putting && part.putting.id === modelData.id ? theme.colors.orange : theme.foreground
                text: part.putting && part.putting.id === modelData.id
                      ? qsTr("Put %1 back as the snapshot holds it? A moment snapshot is taken first, to undo it with.").arg(modelData.title)
                      : qsTr("%1: %2").arg(modelData.title).arg(modelData.details.map(field => field.field).join(", "))
            }
            AppButton {
                objectName: "hubRestoreBook"
                visible: !(part.putting && part.putting.id === modelData.id)
                enabled: !part.busy
                text: qsTr("Put Back…")
                onClicked: part.putting = modelData
            }
            AppButton {
                objectName: "hubRestoreBookYes"
                visible: part.putting !== null && part.putting.id === modelData.id
                enabled: !part.busy
                text: qsTr("Put Back")
                onClicked: {
                    hubsDesk.restoreBook(part.hub.host, { "library": part.diff.library, "snapshot": part.diff.snapshot,
                                                          "book": modelData.id, "parts": ["details", "annotations"] })
                    part.putting = null
                }
            }
            AppButton {
                visible: part.putting !== null && part.putting.id === modelData.id
                text: qsTr("Cancel")
                onClicked: part.putting = null
            }
        }
    }
}
