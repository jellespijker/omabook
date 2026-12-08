import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What a hub's background work covers (#329), set from a linked computer: on
// or off, every library or those chosen, and a pause of some hours; with what
// waits, and why it stopped where it did. Where its AI sends the work to
// someone else's computer and a change sets it on more books, the hub says
// first how many and about how much would be sent, and waits for a yes.
ColumnLayout {
    id: page
    // The hub, as HubDesk shows it; its "work" as the hub answers it, with "choice".
    property var hub: null
    property bool busy: false
    readonly property var work: hub && hub.work ? hub.work : ({})
    readonly property var choice: work.choice || null
    readonly property var confirm: hub && hub.workConfirm ? hub.workConfirm : null
    readonly property var kept: hub && hub.libraries ? hub.libraries.map(library => library.name) : []
    // The libraries ticked, while the person chooses.
    property var chosen: []

    spacing: 8

    function begin() {
        chosen = choice && choice.libraries.length > 0 ? choice.libraries.slice() : kept.slice()
        if (hub)
            hubsDesk.leaveWorkConfirm(hub.host)
    }
    function toggle(name, on) {
        const now = chosen.filter(each => each !== name)
        if (on)
            now.push(name)
        chosen = now
    }
    // The change as work-set takes it; `books`, those confirmed after a yes.
    function save(change, books) {
        if (books !== undefined)
            change.confirm = { "books": books }
        hubsDesk.setWork(hub.host, change)
    }
    // What the person asked last, sent again with the yes.
    property var asked: ({})

    Label {
        objectName: "hubWorkTooOld"
        Layout.fillWidth: true
        visible: page.hub !== null && page.choice === null
        wrapMode: Text.Wrap
        color: theme.colors.orange
        text: qsTr("What the hub's work covers can't be set from this computer: update Omabook on the hub.")
    }
    Label {
        objectName: "hubWorkNow"
        Layout.fillWidth: true
        visible: page.choice !== null
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: page.work.stopped ? theme.colors.orange : theme.foreground
        text: page.choice === null ? ""
            : !page.choice.on ? qsTr("Background work is off: the hub builds no graphs.")
            : page.choice.paused_until ? qsTr("Background work is paused until %1.").arg(new Date(page.choice.paused_until).toLocaleString(Qt.locale(), Locale.ShortFormat))
            : page.work.stopped ? qsTr("Background work has stopped, as it kept failing: %1").arg(page.work.stoppedWhy || "")
            : qsTr("Background work is on.")
    }
    Label {
        Layout.fillWidth: true
        visible: page.choice !== null
        wrapMode: Text.Wrap
        color: theme.colors.muted
        text: qsTr("%Ln books wait for their graph.", "", page.work.waiting || 0)
    }
    Switch {
        id: on
        objectName: "hubWorkOn"
        visible: page.choice !== null
        enabled: !page.busy && page.confirm === null
        checked: page.choice !== null && page.choice.on
        text: qsTr("Build the books' graphs on the hub")
        onToggled: {
            page.asked = { "on": checked }
            page.save(page.asked)
        }
    }
    Label {
        Layout.fillWidth: true
        visible: page.choice !== null && page.kept.length > 1
        font.bold: true
        text: qsTr("For these libraries")
    }
    Repeater {
        model: page.choice !== null && page.kept.length > 1 ? page.kept : []
        delegate: CheckBox {
            required property string modelData
            objectName: "hubWorkLibrary"
            text: modelData
            enabled: page.confirm === null
            checked: page.chosen.indexOf(modelData) >= 0
            onToggled: page.toggle(modelData, checked)
        }
    }
    AppButton {
        objectName: "hubWorkLibraries"
        visible: page.choice !== null && page.kept.length > 1
        enabled: !page.busy && page.confirm === null && page.chosen.length > 0
        text: qsTr("Work on These")
        onClicked: {
            page.asked = { "libraries": page.chosen.length === page.kept.length ? [] : page.chosen }
            page.save(page.asked)
        }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: page.choice !== null && page.choice.on
        spacing: 8
        SpinBox {
            id: hours
            objectName: "hubWorkPauseHours"
            from: 1
            to: 720
            value: 8
            editable: true
            Accessible.name: qsTr("Hours")
        }
        AppButton {
            objectName: "hubWorkPause"
            enabled: !page.busy && page.confirm === null
            text: qsTr("Pause for These Hours")
            onClicked: page.save({ "pause_hours": hours.value })
        }
        AppButton {
            objectName: "hubWorkResume"
            visible: page.choice !== null && page.choice.paused_until !== undefined
            enabled: !page.busy && page.confirm === null
            text: qsTr("Go On Now")
            onClicked: {
                page.asked = { "pause_hours": 0 }
                page.save(page.asked)
            }
        }
    }
    // Nothing is changed yet: what a yes would send.
    Label {
        objectName: "hubWorkConfirm"
        Layout.fillWidth: true
        visible: page.confirm !== null
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: theme.colors.orange
        font.bold: true
        text: page.confirm === null ? ""
            : qsTr("%Ln books would wait: the hub would send up to about %1 characters of them, in %2 requests, to %3. Allow this?", "", page.confirm.books)
                  .arg(Number(page.confirm.characters).toLocaleString(Qt.locale(), 'f', 0)).arg(page.confirm.requests).arg(page.confirm.to)
    }
    Flow {
        Layout.fillWidth: true
        visible: page.confirm !== null
        spacing: 6
        AppButton {
            objectName: "hubWorkAllow"
            enabled: !page.busy
            primary: true
            text: qsTr("Allow")
            onClicked: page.save(Object.assign({}, page.asked), page.confirm.books)
        }
        AppButton {
            objectName: "hubWorkRefuse"
            text: qsTr("Cancel")
            onClicked: hubsDesk.leaveWorkConfirm(page.hub.host)
        }
    }
}
