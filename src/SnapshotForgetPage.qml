import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Forgetting the snapshots chosen in the list (#440, ADR 0025): the dry run
// first, what would go at each place (this computer, each destination) and
// roughly the room it gives back there, a
// destination not reached said as such, and the warning that nothing brings
// a forgotten snapshot back. Nothing goes until Forget Them; the keyboard
// starts on Cancel.
ColumnLayout {
    id: page
    required property SnapshotWords words
    signal cancelled()
    signal confirmed()
    spacing: 8

    onVisibleChanged: if (visible) cancel.forceActiveFocus()

    Repeater {
        model: snapshotDesk.forgetPlan
        delegate: ColumnLayout {
            id: place
            required property var modelData
            Layout.fillWidth: true
            spacing: 2
            Label {
                objectName: "snapshotForgetPlace"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.bold: true
                text: place.modelData.here ? qsTr("This computer") : place.modelData.place
            }
            Label {
                objectName: "snapshotForgetUnreached"
                visible: !place.modelData.reached
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: theme.colors.orange
                text: qsTr("Not reached now (%1). Any of these it holds goes once it is reached, at night.").arg(place.modelData.error || "")
            }
            Label {
                objectName: "snapshotForgetFreed"
                visible: place.modelData.freed !== undefined && place.modelData.snapshots.length > 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: theme.colors.muted
                text: qsTr("About %1 given back there.").arg(Qt.locale().formattedDataSize(place.modelData.freed || 0))
            }
            Label {
                visible: place.modelData.snapshots.length === 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: theme.colors.muted
                text: qsTr("None of them is kept there.")
            }
            Repeater {
                model: place.modelData.snapshots
                Label {
                    required property var modelData
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: "%1 · %2".arg(page.words.named(modelData)).arg(modelData.id.slice(0, 8))
                }
            }
        }
    }
    Label {
        objectName: "snapshotForgetWarning"
        visible: snapshotDesk.forgetPlan.length > 0
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: theme.colors.red
        font.bold: true
        text: qsTr("Nothing brings a forgotten snapshot back. The room only they took is given back.")
    }
    Flow {
        Layout.fillWidth: true
        spacing: 8
        AppButton {
            id: cancel
            objectName: "snapshotForgetCancel"
            text: qsTr("Cancel")
            onClicked: page.cancelled()
        }
        AppButton {
            objectName: "snapshotForgetYes"
            visible: snapshotDesk.forgetPlan.length > 0
            enabled: snapshotDesk.doing === ""
            text: qsTr("Forget Them")
            onClicked: page.confirmed()
        }
    }
}
