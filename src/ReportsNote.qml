import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Crash reports, said once in a build that can send them (#18): what is sent
// and what never is, with sending and not sending as two buttons of equal
// weight. Nothing is sent before one of them is pressed. Like the other
// offers at the bottom of the window it takes no focus of its own.
Rectangle {
    id: note
    objectName: "reportsNote"

    width: Math.min(win.width - 2 * win.dialogEdge, 760)
    height: words.implicitHeight + 24
    radius: theme.radius
    color: theme.background
    border.color: theme.colors.muted
    LayoutMirroring.enabled: win.rightToLeft
    LayoutMirroring.childrenInherit: true

    ColumnLayout {
        id: words
        anchors.fill: parent
        anchors.margins: 12
        spacing: 6

        Label {
            objectName: "reportsNoteText"
            Layout.fillWidth: true
            text: qsTr("Send crash reports? They help find what breaks Omabook, and go to Sentry, in the EU.")
            wrapMode: Text.Wrap
        }
        Label {
            Layout.fillWidth: true
            text: qsTr("Sent: versions, where it crashed and the program's own words about it. Never your books, their titles, your notes or questions, file names, your name or your computer's. Nothing is sent until you answer.")
            color: theme.colors.muted
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        DialogActions {
            AppButton {
                objectName: "reportsNoteWhat"
                text: qsTr("What Is Sent")
                focusPolicy: Qt.TabFocus
                onClicked: {
                    help.show()
                    help.goTo("reports")
                }
            }
            AppButton {
                objectName: "reportsNoteDecline"
                text: qsTr("Don't Send")
                focusPolicy: Qt.TabFocus
                onClicked: reportsDesk.answer(false)
            }
            AppButton {
                objectName: "reportsNoteSend"
                text: qsTr("Send Reports")
                focusPolicy: Qt.TabFocus
                onClicked: reportsDesk.answer(true)
            }
        }
    }
}
