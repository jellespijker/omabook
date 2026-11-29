import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Crash reports in the settings (#18): the switch, the last report as it was
// sent, and a new id for this install. A build with no address to send to
// says so, and offers nothing to switch.
ColumnLayout {
    id: section
    objectName: "reportsSettings"
    spacing: 8

    Label { text: qsTr("Crash reports"); font.pixelSize: 16; font.bold: true; Layout.topMargin: 8 }
    Label {
        objectName: "reportsNone"
        visible: !reportsDesk.available
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: theme.colors.muted
        text: qsTr("This build of Omabook has no address to send crash reports to, so it sends none.")
    }
    CheckBox {
        objectName: "reportsSwitch"
        visible: reportsDesk.available
        Layout.fillWidth: true
        text: qsTr("Send crash reports")
        // Off until it has been said what is sent: nothing goes before.
        checked: settings.reports && settings.reportsTold
        onToggled: reportsDesk.answer(checked)
    }
    Label {
        objectName: "reportsHeldOff"
        visible: reportsDesk.available && text !== ""
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: theme.colors.muted
        text: { translator.language; return reportsDesk.heldOff }
    }
    Label {
        visible: reportsDesk.available
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: theme.colors.muted
        text: qsTr("Sent: versions, where it crashed and the program's own words about it. Never your books, their titles, your notes or questions, file names, your name or your computer's.")
    }
    DialogActions {
        visible: reportsDesk.available
        AppButton {
            objectName: "reportsWhat"
            text: qsTr("What Is Sent")
            onClicked: {
                prefs.close()
                help.show()
                help.goTo("reports")
            }
        }
        AppButton {
            objectName: "reportsShowLast"
            text: qsTr("Show the Last Report")
            onClicked: lastReport.show()
        }
        AppButton {
            objectName: "reportsResetId"
            text: qsTr("Reset the Install ID")
            onClicked: {
                reportsDesk.resetId()
                renewed.visible = true
            }
        }
    }
    Label {
        id: renewed
        objectName: "reportsRenewed"
        visible: false
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("This install has a new id.")
    }
    ReportPopup { id: lastReport }
}
