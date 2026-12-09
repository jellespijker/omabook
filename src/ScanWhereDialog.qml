import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// "Show me where" (#400): the photo a paper copy was seen in by a scan, the
// rest of it dimmed and the place it was seen lit, so that it can be found on
// the shelf. The photo is never mirrored, in a language written right to left too.
AppPopup {
    id: dialog
    objectName: "scanWhere"
    widest: 960
    // The copy, as CopyDesk.of lists it, and where it was seen, as ScanDesk.where says.
    property var copy: ({})
    property var seen: ({})
    readonly property bool shown: !!seen.file && seen.width > 0

    function show(asked) {
        copy = asked
        seen = backend.scans.where(asked.id)
        open()
    }

    DialogBody {
        Label {
            objectName: "scanWhereHeading"
            Layout.fillWidth: true
            // "Where Copy 1 was seen"
            text: qsTr("Where %1 was seen").arg(dialog.copy.name || "")
            textFormat: Text.PlainText
            font.pixelSize: 18
            font.bold: true
            wrapMode: Text.Wrap
        }
        Label {
            objectName: "scanWhereRead"
            Layout.fillWidth: true
            text: dialog.seen.read || ""
            textFormat: Text.PlainText
            color: theme.colors.muted
            wrapMode: Text.Wrap
        }
        Item {
            id: frame
            objectName: "scanWhereFrame"
            Layout.fillWidth: true
            // As tall as the photo at this width, and no taller than leaves the dialog room for the rest.
            Layout.preferredHeight: dialog.shown ? Math.min(width * dialog.seen.height / dialog.seen.width, Math.max(120, win.height - 260)) : 0
            visible: dialog.shown
            Accessible.role: Accessible.Graphic
            // "The photo it was seen in, Barcode: ISBN 9780306406157 lit"
            Accessible.name: qsTr("The photo it was seen in, with %1 lit").arg(dialog.seen.read || "")

            Image {
                id: photo
                objectName: "scanWherePhoto"
                anchors.fill: parent
                source: dialog.shown ? dialog.seen.file : ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
            }
            // How large one of the photo's pixels is on screen, and where the photo stands in the frame.
            readonly property real onScreen: dialog.shown ? photo.paintedWidth / dialog.seen.width : 0
            readonly property real photoLeft: (width - photo.paintedWidth) / 2
            readonly property real photoTop: (height - photo.paintedHeight) / 2
            readonly property var region: dialog.seen.region || ({ x: 0, y: 0, width: 0, height: 0 })

            Rectangle {
                x: frame.photoLeft
                y: frame.photoTop
                width: photo.paintedWidth
                height: photo.paintedHeight
                visible: photo.status === Image.Ready
                color: "black"
                opacity: 0.55
            }
            // The place it was seen, at full brightness over the dimmed photo, and ringed.
            Image {
                objectName: "scanWhereLitPiece"
                x: frame.photoLeft + frame.region.x * frame.onScreen
                y: frame.photoTop + frame.region.y * frame.onScreen
                width: frame.region.width * frame.onScreen
                height: frame.region.height * frame.onScreen
                visible: photo.status === Image.Ready
                source: photo.source
                sourceClipRect: Qt.rect(frame.region.x, frame.region.y, frame.region.width, frame.region.height)
                asynchronous: true
            }
            Rectangle {
                objectName: "scanWhereLit"
                x: frame.photoLeft + frame.region.x * frame.onScreen - border.width
                y: frame.photoTop + frame.region.y * frame.onScreen - border.width
                width: frame.region.width * frame.onScreen + 2 * border.width
                height: frame.region.height * frame.onScreen + 2 * border.width
                visible: photo.status === Image.Ready
                color: "transparent"
                border.color: theme.accent
                border.width: 3
                radius: 2
            }
        }
        Label {
            objectName: "scanWhereMissing"
            Layout.fillWidth: true
            visible: !dialog.shown
            text: qsTr("The photo is still to come from your other computer. Once a sync brings it, it is shown here.")
            wrapMode: Text.Wrap
        }
        actions: [
            AppButton { objectName: "scanWhereClose"; text: qsTr("Close"); primary: true; onClicked: dialog.close() }
        ]
    }
}
