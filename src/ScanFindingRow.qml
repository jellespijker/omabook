import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One finding that waits, in the review list (#400): its piece of the photo,
// what was read there and why it waits, and the way to say what it is, by its
// ISBN or its title, or to dismiss it. One whose book has a copy elsewhere is
// answered as that copy, moved here, or as a second copy (#399). Beside each other where there is room,
// the piece over the rest in a narrow window.
GridLayout {
    id: row
    // The finding, as ScanDesk.waiting lists it.
    property var finding: ({})
    // Asked to be dismissed, or answered as a copy that moved or a second
    // copy (#399): the list does it, as the row goes with it.
    signal dismissAsked()
    signal answerAsked(bool moved)

    readonly property real cropSide: win.compact ? 96 : 128
    // Whether what is typed can be added exactly as typed: when no catalog knew it, or none could be asked.
    readonly property bool takesAsTyped: (finding.reason === "unknown" || finding.reason === "not_looked_up") && typed.text.trim() !== ""

    function correct(asTyped) {
        if (typed.text.trim() !== "" && !backend.scans.busy)
            backend.scans.correct(finding.id, typed.text, asTyped)
    }

    columns: win.compact ? 1 : 2
    columnSpacing: 12
    rowSpacing: 8
    Accessible.role: Accessible.ListItem
    // "Barcode: ISBN 9780306406157, No catalog knows it. …"
    Accessible.name: [finding.read || "", finding.why || ""].filter(part => part !== "").join(", ")

    Rectangle {
        objectName: "findingCrop"
        Layout.preferredWidth: row.cropSide
        Layout.preferredHeight: row.cropSide
        Layout.alignment: Qt.AlignTop
        color: "transparent"
        border.color: theme.colors.selection
        radius: Math.min(4, theme.radius)
        Image {
            objectName: "findingPiece"
            anchors.fill: parent
            anchors.margins: 1
            visible: !!row.finding.file
            source: row.finding.file || ""
            sourceClipRect: row.finding.crop ? Qt.rect(row.finding.crop.x, row.finding.crop.y, row.finding.crop.width, row.finding.crop.height)
                                             : undefined
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            Accessible.role: Accessible.Graphic
            Accessible.name: qsTr("Where it was seen in the photo")
        }
        Label {
            anchors.fill: parent
            anchors.margins: 6
            visible: !row.finding.file
            text: qsTr("The photo is still to come from your other computer.")
            color: theme.colors.muted
            font.pixelSize: 11
            wrapMode: Text.Wrap
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 6
        Label {
            objectName: "findingRead"
            Layout.fillWidth: true
            text: row.finding.read || ""
            textFormat: Text.PlainText
            font.bold: true
            wrapMode: Text.Wrap
        }
        Label {
            objectName: "findingWhy"
            Layout.fillWidth: true
            text: row.finding.why || ""
            textFormat: Text.PlainText
            color: theme.colors.muted
            wrapMode: Text.Wrap
        }
        // A copy that stands elsewhere, moved here, or a second copy (#399).
        Flow {
            Layout.fillWidth: true
            visible: row.finding.reason === "moved"
            spacing: 8
            AppButton {
                objectName: "findingMoved"
                text: qsTr("It Moved Here")
                // "It moved here: Barcode: ISBN 9780306406157"
                Accessible.name: qsTr("It moved here: %1").arg(row.finding.read || "")
                wraps: true
                width: Math.min(implicitWidth, parent.width)
                onClicked: row.answerAsked(true)
            }
            AppButton {
                objectName: "findingSecond"
                text: qsTr("A Second Copy")
                // "A second copy: Barcode: ISBN 9780306406157"
                Accessible.name: qsTr("A second copy: %1").arg(row.finding.read || "")
                wraps: true
                width: Math.min(implicitWidth, parent.width)
                onClicked: row.answerAsked(false)
            }
        }
        TextField {
            id: typed
            objectName: "findingTyped"
            Layout.fillWidth: true
            Material.roundedScale: theme.radius
            placeholderText: qsTr("Its ISBN or its title")
            Accessible.name: placeholderText
            onAccepted: row.correct(false)
        }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            AppButton {
                objectName: "findingCorrect"
                text: qsTr("Add")
                // "Add what you typed for Barcode: ISBN 9780306406157"
                Accessible.name: qsTr("Add what you typed for %1").arg(row.finding.read || "")
                enabled: typed.text.trim() !== "" && !backend.scans.busy
                wraps: true
                width: Math.min(implicitWidth, parent.width)
                onClicked: row.correct(false)
            }
            AppButton {
                objectName: "findingAsTyped"
                visible: row.takesAsTyped
                text: qsTr("Add the Title as Typed")
                enabled: !backend.scans.busy
                wraps: true
                width: Math.min(implicitWidth, parent.width)
                onClicked: row.correct(true)
            }
            AppButton {
                objectName: "findingDismiss"
                text: qsTr("Dismiss")
                // "Dismiss Barcode: ISBN 9780306406157"
                Accessible.name: qsTr("Dismiss %1").arg(row.finding.read || "")
                wraps: true
                width: Math.min(implicitWidth, parent.width)
                onClicked: row.dismissAsked()
            }
        }
    }
}
