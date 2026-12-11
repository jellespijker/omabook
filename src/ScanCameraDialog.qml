import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia
import Omabook

// Books held up to the computer's camera one by one (#388): what the camera
// sees, and each book whose barcode is read, listed as it is read, once
// however long it is held up. Closing it, with Done or Escape, scans the
// books read as one scan, as photos of them are (ScanCamera).
AppPopup {
    id: dialog
    objectName: "scanCamera"
    widest: 720
    // The books read were scanned (`scan` its number), or could not be: `said` in the window's words.
    signal scanned(var scan, string said, bool waits)

    function show() {
        open()
        reader.start()
    }
    onClosed: reader.finish()

    ScanCamera {
        id: reader
        objectName: "scanCameraReader"
        source: backend
        output: view
        onScanned: (scan, said, waits) => dialog.scanned(scan, said, waits)
    }

    DialogBody {
        Label {
            objectName: "scanCameraHeading"
            Layout.fillWidth: true
            text: qsTr("Scan Books with the Camera")
            font.pixelSize: 18
            font.bold: true
            wrapMode: Text.Wrap
        }
        Label {
            Layout.fillWidth: true
            text: qsTr("Hold up one book at a time, its barcode toward the camera. Each book is listed once, however long you hold it up. Close this when you are done, and they are added.")
            color: theme.colors.muted
            wrapMode: Text.Wrap
        }
        VideoOutput {
            id: view
            objectName: "scanCameraView"
            Layout.fillWidth: true
            // Four by three at this width, and no taller than leaves the dialog room for the rest.
            Layout.preferredHeight: reader.running ? Math.min(width * 3 / 4, Math.max(120, win.height - 320)) : 0
            visible: reader.running
            fillMode: VideoOutput.PreserveAspectFit
            Accessible.role: Accessible.Graphic
            Accessible.name: qsTr("What the camera sees")
        }
        Label {
            objectName: "scanCameraSaid"
            Layout.fillWidth: true
            visible: text !== ""
            text: reader.said
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
        Label {
            objectName: "scanCameraCount"
            Layout.fillWidth: true
            // "2 books read"
            text: reader.read.length > 0 ? qsTr("%n books read", "", reader.read.length) : qsTr("No book read yet.")
            font.bold: reader.read.length > 0
            wrapMode: Text.Wrap
        }
        Repeater {
            model: reader.read
            Label {
                required property string modelData
                required property int index
                objectName: "scanCameraRead-" + index
                Layout.fillWidth: true
                text: qsTr("Barcode: ISBN %1").arg(modelData)
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
        }
        actions: [
            AppButton { objectName: "scanCameraDone"; text: qsTr("Done"); primary: true; onClicked: dialog.close() }
        ]
    }
}
