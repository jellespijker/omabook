import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A hub's backups (#329), set from a linked computer: whether its snapshots
// are set up, the hour of the night they are taken, how its jobs went, and
// the destinations they are copied to. Setting them up, and adding a
// destination, makes a recovery key the hub shows this computer once, which
// is kept nowhere here; removing a destination asks first. A book is put back
// as a snapshot holds it below (HubRestorePart).
ColumnLayout {
    id: page
    // The hub, as HubDesk shows it; its "backups" as the hub answers them.
    property var hub: null
    property bool busy: false
    readonly property var backups: hub && hub.backups ? hub.backups : null
    readonly property var key: hubsDesk.recoveryKey.key && hub && hubsDesk.recoveryKey.host === hub.host ? hubsDesk.recoveryKey : null
    // Whether setting them up, or the removal of this destination, waits for a yes.
    property bool settingUp: false
    property string removing: ""
    // The credentials restic's backends read, as the hub takes them.
    readonly property var credentialNames: ["AWS_ACCESS_KEY_ID", "AWS_SECRET_ACCESS_KEY", "AWS_SESSION_TOKEN", "AWS_DEFAULT_REGION",
                                            "B2_ACCOUNT_ID", "B2_ACCOUNT_KEY", "AZURE_ACCOUNT_NAME", "AZURE_ACCOUNT_KEY", "AZURE_ACCOUNT_SAS",
                                            "RESTIC_REST_USERNAME", "RESTIC_REST_PASSWORD"]

    spacing: 8

    function begin() {
        settingUp = false
        removing = ""
        restore.begin()
    }
    function shownTime(text) {
        return text ? new Date(text).toLocaleString(Qt.locale(), Locale.ShortFormat) : ""
    }
    function credentials() {
        const given = {}
        for (const row of [first, second])
            if (row.value !== "")
                given[row.name] = row.value
        return given
    }

    component Credential: RowLayout {
        readonly property string name: names.currentText
        readonly property string value: secret.text
        function clear() { secret.text = "" }
        Layout.fillWidth: true
        spacing: 8
        ComboBox {
            id: names
            Layout.preferredWidth: 240
            model: page.credentialNames
            Accessible.name: qsTr("Credential")
        }
        TextField {
            id: secret
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: qsTr("Its value, if the place needs it")
            Accessible.name: qsTr("Value")
        }
    }

    Label {
        objectName: "hubBackupsTooOld"
        Layout.fillWidth: true
        visible: page.hub !== null && page.backups === null
        wrapMode: Text.Wrap
        color: theme.colors.orange
        text: qsTr("The hub's backups can't be set from this computer: update Omabook on the hub.")
    }
    // The recovery key just made: shown this once.
    ColumnLayout {
        objectName: "hubBackupsKey"
        Layout.fillWidth: true
        visible: page.key !== null
        spacing: 8
        PlainCopy { id: copier }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.bold: true
            text: page.key === null ? "" : page.key["for"] === "" ? qsTr("The recovery key of the hub's snapshots, shown this once")
                                                                 : qsTr("The recovery key of %1, shown this once").arg(page.key["for"])
        }
        RowLayout {
            Layout.fillWidth: true
            TextField {
                objectName: "hubBackupsKeyText"
                Layout.fillWidth: true
                readOnly: true
                selectByMouse: true
                font.family: "monospace"
                text: page.key === null ? "" : page.key.key
                Material.roundedScale: theme.radius
            }
            AppButton {
                text: qsTr("Copy")
                onClicked: copier.copyText(page.key.key)
            }
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: theme.colors.orange
            text: qsTr("Keep it away from the hub and from this computer: printed, or in a password manager. Without it nothing kept there can be restored.")
        }
        AppButton {
            objectName: "hubBackupsKeyKept"
            text: qsTr("I Have Kept It")
            onClicked: hubsDesk.forgetRecoveryKey()
        }
    }
    Label {
        objectName: "hubBackupsState"
        Layout.fillWidth: true
        visible: page.backups !== null && page.key === null
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: page.backups && page.backups.set_up && !page.backups.backed_up ? theme.colors.orange : theme.foreground
        text: page.backups === null ? ""
            : !page.backups.set_up ? qsTr("The hub's snapshots aren't set up: nothing of its libraries can be restored.")
            : page.backups.backed_up ? qsTr("Snapshots in %1, copied to a second disk and away from home.").arg(page.backups.repository)
            : qsTr("Snapshots in %1. Not backed up yet: add a second disk and a place away from home.").arg(page.backups.repository)
    }
    Label {
        objectName: "hubBackupsSetUpQuestion"
        Layout.fillWidth: true
        visible: page.settingUp
        wrapMode: Text.Wrap
        color: theme.colors.orange
        text: qsTr("Set up the hub's snapshots? The hub makes their recovery key and shows it here once; keep it, as nothing can be restored without it.")
    }
    Flow {
        Layout.fillWidth: true
        visible: page.backups !== null && !page.backups.set_up && page.key === null
        spacing: 6
        AppButton {
            objectName: "hubBackupsSetUp"
            visible: !page.settingUp
            enabled: !page.busy
            primary: true
            text: qsTr("Set Up Snapshots…")
            onClicked: page.settingUp = true
        }
        AppButton {
            objectName: "hubBackupsSetUpYes"
            visible: page.settingUp
            enabled: !page.busy
            text: qsTr("Set Up")
            onClicked: {
                page.settingUp = false
                hubsDesk.setUpBackups(page.hub.host)
            }
        }
        AppButton {
            visible: page.settingUp
            text: qsTr("Cancel")
            onClicked: page.settingUp = false
        }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: page.backups !== null && page.backups.set_up
        spacing: 8
        Label { text: qsTr("Every night at") }
        SpinBox {
            id: hour
            objectName: "hubBackupsHour"
            from: 0
            to: 23
            value: page.backups ? page.backups.hour : 3
            editable: true
            Accessible.name: qsTr("Hour")
        }
        AppButton {
            objectName: "hubBackupsHourSave"
            enabled: !page.busy && page.backups !== null && hour.value !== page.backups.hour
            text: qsTr("Save")
            onClicked: hubsDesk.setBackupHour(page.hub.host, hour.value)
        }
    }
    Repeater {
        model: page.backups && page.backups.set_up ? Object.keys(page.backups.jobs || {}) : []
        delegate: Label {
            required property string modelData
            readonly property var job: page.backups.jobs[modelData]
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: job.ran && !job.done ? theme.colors.orange : theme.colors.muted
            font.pixelSize: 12
            text: !job.ran ? qsTr("%1: not run yet").arg(modelData)
                : job.done ? qsTr("%1: done %2").arg(modelData).arg(page.shownTime(job.ran))
                : qsTr("%1: failed %2: %3").arg(modelData).arg(page.shownTime(job.ran)).arg(job.said)
        }
    }
    Repeater {
        model: page.backups && page.backups.set_up ? page.backups.destinations : []
        delegate: RowLayout {
            required property var modelData
            Layout.fillWidth: true
            spacing: 8
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                color: page.removing === modelData.name ? theme.colors.orange : theme.foreground
                text: page.removing === modelData.name ? qsTr("Copy the snapshots to %1 no more? What is kept there stays.").arg(modelData.name)
                    : qsTr("%1 (%2): %3").arg(modelData.name).arg(modelData.kind).arg(modelData.location)
            }
            AppButton {
                objectName: "hubDestinationRemove"
                visible: page.removing !== modelData.name
                enabled: !page.busy
                text: qsTr("Remove…")
                onClicked: page.removing = modelData.name
            }
            AppButton {
                visible: page.removing === modelData.name
                enabled: !page.busy
                text: qsTr("Remove")
                onClicked: {
                    hubsDesk.removeDestination(page.hub.host, modelData.name)
                    page.removing = ""
                }
            }
            AppButton {
                visible: page.removing === modelData.name
                text: qsTr("Cancel")
                onClicked: page.removing = ""
            }
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: page.backups !== null && page.backups.set_up && page.key === null
        spacing: 6
        Label {
            Layout.fillWidth: true
            font.bold: true
            text: qsTr("Add a destination")
        }
        TextField {
            id: destination
            objectName: "hubDestinationName"
            Layout.fillWidth: true
            placeholderText: qsTr("Its name: letters, digits and dashes")
            Accessible.name: qsTr("Name")
        }
        TextField {
            id: location
            objectName: "hubDestinationLocation"
            Layout.fillWidth: true
            placeholderText: qsTr("Where: a folder in %1, or sftp:, rest:, s3:, b2:, azure:, rclone: or hub:").arg(page.backups ? page.backups.disks : "")
            Accessible.name: qsTr("Where")
            inputMethodHints: Qt.ImhNoAutoUppercase
        }
        Credential { id: first }
        Credential { id: second }
        AppButton {
            objectName: "hubDestinationAdd"
            enabled: !page.busy && destination.text.trim() !== "" && location.text.trim() !== ""
            text: qsTr("Add on the Hub")
            onClicked: {
                hubsDesk.addDestination(page.hub.host, destination.text, location.text, page.credentials())
                first.clear()
                second.clear()
            }
        }
    }
    HubRestorePart {
        id: restore
        Layout.fillWidth: true
        visible: page.backups !== null && page.backups.set_up && page.key === null
        hub: page.hub
        busy: page.busy
    }
}
