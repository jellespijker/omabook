import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Reports, said once in a build that can send them (#18, #326): that they are
// on, what is sent and what never is, with keeping them on and turning them off
// as two buttons of equal weight. The run that shows this sends nothing. Like
// the other offers at the bottom of the window it takes no focus of its own.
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
    Component.onCompleted: reportsDesk.shown()

    ColumnLayout {
        id: words
        anchors.fill: parent
        anchors.margins: 12
        spacing: 6

        Label {
            objectName: "reportsNoteText"
            Layout.fillWidth: true
            text: qsTr("Reports are on: crashes, errors and each start of Omabook go to Sentry, in the EU. You can turn this off.")
            wrapMode: Text.Wrap
        }
        Label {
            Layout.fillWidth: true
            text: qsTr("Sent: versions, crashes in the program's own words, how long each run lasted and a random id. Never your books, notes, file names or names. Nothing is sent this time.")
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
                    help.need().show()
                    help.need().goTo("reports")
                }
            }
            AppButton {
                objectName: "reportsNoteDecline"
                text: qsTr("Turn Off")
                focusPolicy: Qt.TabFocus
                onClicked: reportsDesk.answer(false)
            }
            AppButton {
                objectName: "reportsNoteSend"
                text: qsTr("Keep On")
                focusPolicy: Qt.TabFocus
                onClicked: reportsDesk.answer(true)
            }
        }
    }
}
