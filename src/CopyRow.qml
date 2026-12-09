import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One paper copy in a book's details (#395): what it is called, what else is
// known of it, where it stands (#396), and the way to change or remove it; a
// copy a scan made is shown where it was seen in the photo (#400). What is built on copies
// and has something to show of one (where it stands, whom it is lent to)
// puts it inside a row, under these lines:
//
//     CopyRow { copy: modelData; Label { text: ... } }
ColumnLayout {
    id: row
    // The copy, as CopyDesk.of lists it.
    property var copy: ({})
    // What else is shown of this copy, under its lines.
    default property alias more: extras.data
    // Asked to change it, or to remove it; or to be shown where it was seen.
    signal changeAsked()
    signal whereAsked()
    // Where it was seen, when a scan made it (ScanDesk.where); empty otherwise.
    readonly property var seen: {
        backend.scans.revision
        return row.copy.id > 0 ? backend.scans.where(row.copy.id) : ({})
    }

    spacing: 2
    Accessible.role: Accessible.ListItem
    Accessible.name: [row.copy.name || "", row.copy.about || "", row.copy.spot_path || ""].filter(part => part !== "").join(", ")

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Label {
                objectName: "copyName"
                Layout.fillWidth: true
                text: row.copy.name || ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
            Label {
                objectName: "copyAbout"
                Layout.fillWidth: true
                visible: text !== ""
                text: row.copy.about || ""
                textFormat: Text.PlainText
                color: theme.colors.muted
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            // Where it stands (#396): the path of its spot, "Study › Left cabinet › Shelf 2".
            Label {
                objectName: "copySpot"
                Layout.fillWidth: true
                visible: text !== ""
                text: row.copy.spot_path || ""
                textFormat: Text.PlainText
                color: theme.colors.muted
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            // "Show me where" (#400), for a copy a scan made.
            AppButton {
                objectName: "copyWhere"
                visible: row.seen.region !== undefined
                text: qsTr("Show Me Where")
                // "Show where the paper copy 6th was seen"
                Accessible.name: qsTr("Show where the paper copy %1 was seen").arg(row.copy.name || "")
                wraps: true
                Layout.maximumWidth: parent.width
                onClicked: row.whereAsked()
            }
        }
        AppButton {
            objectName: "copyChange"
            text: qsTr("Change")
            // "Change the paper copy 6th"
            Accessible.name: qsTr("Change the paper copy %1").arg(row.copy.name || "")
            onClicked: row.changeAsked()
        }
    }
    ColumnLayout {
        id: extras
        Layout.fillWidth: true
        visible: children.length > 0
        spacing: 2
    }
}
