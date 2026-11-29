import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Bringing books up to date, in the window (#318): its dialog and key, the
// offer made once after an update that raised a version, and a line while the
// work goes on with the dialog closed. Nothing starts by itself.
Item {
    id: layer
    anchors.fill: parent
    z: 40
    readonly property alias opened: dialog.opened
    readonly property var updates: backend.aiUpdates

    function show(id) { dialog.show(id) }
    Component.onCompleted: updates.look()

    AiUpdateDialog { id: dialog }
    Key {
        command: "library.ai_update"
        when: !win.inReader && !win.graphShown && !win.chronologyShown
        onActivated: dialog.show(win.selectedBookId())
    }

    // Quietly at the top, taking no focus, as the offers at the foot do.
    Rectangle {
        objectName: "aiUpdateOffer"
        visible: layer.updates.offered && !win.inReader
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 12
        width: Math.min(parent.width - 2 * win.dialogEdge, 640)
        height: offer.implicitHeight + 24
        radius: theme.radius
        color: theme.background
        border.color: theme.colors.muted
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        GridLayout {
            id: offer
            anchors.fill: parent
            anchors.margins: 12
            columns: win.compact ? 1 : 2
            columnSpacing: 8
            rowSpacing: 8
            Label {
                objectName: "aiUpdateOfferText"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("%Ln books can gain from newer AI features. Nothing is sent until you say so.", "", layer.updates.behind.length)
            }
            DialogActions {
                Layout.fillWidth: win.compact
                AppButton {
                    objectName: "aiUpdateOfferDecline"
                    text: qsTr("No Thanks")
                    focusPolicy: Qt.TabFocus
                    onClicked: layer.updates.answerOffer()
                }
                AppButton {
                    objectName: "aiUpdateOfferAccept"
                    text: qsTr("Show Me")
                    primary: true
                    focusPolicy: Qt.TabFocus
                    onClicked: { layer.updates.answerOffer(); dialog.show(0) }
                }
            }
        }
    }
    AppButton {
        objectName: "aiUpdateWorking"
        visible: layer.updates.busy && !dialog.opened
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 12
        focusPolicy: Qt.TabFocus
        text: qsTr("Bringing books up to date…")
        onClicked: dialog.open()
    }
}
