import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A hub whose background work has stopped, said on the shelf (#329): which hub,
// why, how many books wait and what to do, with trying again and the Hubs panel
// beside it. Once for all the hubs it is of; closed, it stays away until a hub
// stops anew. Like the other notes at the bottom it takes no focus of its own.
Rectangle {
    id: note
    objectName: "hubTrouble"
    readonly property var troubles: hubsDesk.troubles
    readonly property var first: troubles.length > 0 ? troubles[0] : null

    width: Math.min(win.width - 2 * win.dialogEdge, 760)
    height: words.implicitHeight + 24
    radius: theme.radius
    color: theme.background
    border.color: theme.colors.red
    LayoutMirroring.enabled: win.rightToLeft
    LayoutMirroring.childrenInherit: true

    ColumnLayout {
        id: words
        anchors.fill: parent
        anchors.margins: 12
        spacing: 6

        Label {
            objectName: "hubTroubleText"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: theme.colors.red
            font.bold: true
            text: note.first === null ? ""
                : qsTr("The hub %1 has stopped its background work: %2").arg(note.first.host).arg(note.first.why)
        }
        Label {
            objectName: "hubTroubleTodo"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: theme.colors.muted
            font.pixelSize: 12
            text: note.first === null ? ""
                : qsTr("%Ln books wait for their graph.", "", note.first.waiting) + " " + note.first.todo
        }
        DialogActions {
            AppButton {
                objectName: "hubTroubleClose"
                text: qsTr("Close")
                focusPolicy: Qt.TabFocus
                onClicked: hubsDesk.putTroublesAway()
            }
            AppButton {
                objectName: "hubTroubleOpen"
                text: qsTr("Hubs…")
                focusPolicy: Qt.TabFocus
                onClicked: win.showHubs()
            }
            AppButton {
                objectName: "hubTroubleRetry"
                text: qsTr("Try Again")
                focusPolicy: Qt.TabFocus
                enabled: hubsDesk.doing === ""
                onClicked: if (note.first !== null) hubsDesk.retryWork(note.first.host)
            }
        }
    }
}
