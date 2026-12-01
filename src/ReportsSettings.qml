import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Reports in the settings (#18, #326): the switch, the last report as it was
// sent, and a new id for this install. A build with no address to send to
// says so, and offers nothing to switch.
ColumnLayout {
    id: section
    objectName: "reportsSettings"
    spacing: 8

    Label { text: qsTr("Reports"); font.pixelSize: 16; font.bold: true; Layout.topMargin: 8 }
    Label {
        objectName: "reportsNone"
        visible: !reportsDesk.available
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: theme.colors.muted
        text: qsTr("This build of Omabook has no address to send reports to, so it sends none.")
    }
    WrapCheckBox {
        objectName: "reportsSwitch"
        visible: reportsDesk.available
        Layout.fillWidth: true
        text: qsTr("Send crash reports and count each start")
        // On unless turned off.
        checked: settings.reports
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
        text: qsTr("On unless you turn it off. Sent: versions, crashes in the program's own words, when each run started, how long it lasted and how it ended, and a random id of this install. Never your books, their titles, your notes or questions, file names, your name or your computer's.")
    }
    DialogActions {
        visible: reportsDesk.available
        AppButton {
            objectName: "reportsWhat"
            text: qsTr("What Is Sent")
            onClicked: {
                prefs.close()
                help.need().show()
                help.need().goTo("reports")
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
