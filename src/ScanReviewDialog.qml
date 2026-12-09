import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The review list of the scans (#400): every finding that waits, beside its
// piece of the photo, to be said what it is (its ISBN or its title) or
// dismissed. What is left waits for another day; the scan stays open until
// nothing of it waits. More photos are scanned from here too.
AppPopup {
    id: dialog
    objectName: "scanReview"
    widest: 720
    tallest: 720
    // The findings that wait, as ScanDesk.waiting lists them.
    readonly property var findings: {
        backend.revision
        backend.scans.revision
        return opened ? backend.scans.waiting() : []
    }
    // What became of the last correction or dismissal, in the window's words.
    property string said: ""

    function show() {
        said = ""
        open()
    }
    function dismiss(finding) {
        const problem = backend.scans.dismiss(finding)
        said = problem !== "" ? problem : qsTr("Dismissed.")
    }

    Connections {
        target: backend.scans
        function onCorrected(finding, words, added) { dialog.said = words }
    }

    DialogBody {
        Label {
            objectName: "scanReviewHeading"
            Layout.fillWidth: true
            text: qsTr("Findings to review")
            font.pixelSize: 18
            font.bold: true
            wrapMode: Text.Wrap
        }
        Label {
            Layout.fillWidth: true
            text: dialog.findings.length > 0
                  ? qsTr("Say what each of these is, by its ISBN or its title, or dismiss it. What you leave waits for another day.")
                  : qsTr("Nothing waits for review. Scan photos of books, and what can't be added by itself waits here.")
            color: theme.colors.muted
            wrapMode: Text.Wrap
        }
        Repeater {
            model: dialog.findings
            ScanFindingRow {
                required property var modelData
                required property int index
                objectName: "scanFinding-" + index
                Layout.fillWidth: true
                finding: modelData
                onDismissAsked: dialog.dismiss(modelData.id)
                onAnswerAsked: (moved) => dialog.said = backend.scans.answer(modelData.id, moved)
            }
        }
        noted: dialog.said !== "" || backend.scans.busy
        notes: [
            Label {
                objectName: "scanReviewSaid"
                Layout.fillWidth: true
                visible: text !== ""
                text: backend.scans.busy ? qsTr("Looking it up…") : dialog.said
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
        ]
        actions: [
            AppButton {
                objectName: "scanReviewScan"
                runs: "library.scan"
                text: qsTr("Scan Photos…")
                onClicked: backend.scans.pickPhotos()
            },
            AppButton {
                objectName: "scanReviewSpines"
                runs: "library.scan_spines"
                text: qsTr("Scan Spines…")
                onClicked: backend.scans.pickPhotos(true)
            },
            AppButton { objectName: "scanReviewClose"; text: qsTr("Close"); primary: true; onClicked: dialog.close() }
        ]
    }
}
