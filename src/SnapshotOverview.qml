import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The snapshots' first page (#185): setting them up, or where they are kept
// and the newest in each place, whether that is three copies on two kinds of
// medium with one away from home, the forgets not finished yet, and the list
// of them with a filter. Up and Down move along the list; Return compares the
// one there with now, Space chooses it to forget (#440).
ColumnLayout {
    id: overview
    required property SnapshotWords words
    signal compared(var snapshot)
    signal whole(var snapshot)
    // The ids of the snapshots chosen to forget them.
    signal forgetAsked(var ids)
    spacing: 8

    // Chosen in the list, to forget; one no longer kept is chosen no more.
    property var chosenIds: []
    function choose(id) {
        chosenIds = chosenIds.includes(id) ? chosenIds.filter(each => each !== id) : chosenIds.concat([id])
    }
    Connections {
        target: snapshotDesk
        function onChanged() {
            const kept = overview.chosenIds.filter(id => snapshotDesk.snapshots.some(snapshot => snapshot.id === id))
            if (kept.length !== overview.chosenIds.length)
                overview.chosenIds = kept
        }
    }

    // The snapshots the filter lets through: words of when or why, and a kind.
    property string kindShown: ""
    readonly property var shown: {
        const typed = filter.text.trim().toLowerCase()
        return snapshotDesk.snapshots.filter(snapshot => (kindShown === "" || snapshot.kind === kindShown)
            && (typed === "" || words.named(snapshot).toLowerCase().includes(typed) || snapshot.id.startsWith(typed)))
    }
    readonly property var newest: snapshotDesk.snapshots.length > 0 ? snapshotDesk.snapshots[0] : null

    // A place they are kept, by its name, and how it stands there.
    component Place: GridLayout {
        id: place
        property string name
        default property alias detail: holder.data
        Layout.fillWidth: true
        columns: win.compact ? 1 : 2
        columnSpacing: 16
        rowSpacing: 2
        Label {
            Layout.preferredWidth: win.compact ? -1 : 160
            Layout.fillWidth: win.compact
            Layout.alignment: Qt.AlignTop
            text: place.name
            font.bold: true
            elide: Text.ElideRight
        }
        ColumnLayout {
            id: holder
            Layout.fillWidth: true
            spacing: 2
        }
    }
    component Note: Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: theme.colors.muted
    }

    // Not set up yet: where to keep them, and the recovery key.
    Note {
        visible: !snapshotDesk.ready
        objectName: "snapshotUnready"
        color: snapshotDesk.passwordMissing !== "" ? theme.colors.red : theme.foreground
        text: snapshotDesk.passwordMissing !== "" ? snapshotDesk.passwordMissing : qsTr("Snapshots aren't set up on this computer yet. Each keeps the library as it was at one moment, encrypted and read-only, to go back to; each stores only what changed since the last.")
    }
    TextField {
        id: repository
        objectName: "snapshotRepository"
        visible: !snapshotDesk.ready
        Layout.fillWidth: true
        placeholderText: snapshotDesk.repository
        selectByMouse: true
        Material.roundedScale: theme.radius
    }
    Note {
        visible: !snapshotDesk.ready
        text: qsTr("A folder, or anything restic takes (sftp:host:/path, s3:…, rclone:…); the folder shown when left empty. A recovery key is made and shown once: without it nothing can be restored.")
    }
    TextField {
        id: openKey
        objectName: "snapshotOpenKey"
        visible: !snapshotDesk.ready
        Layout.fillWidth: true
        placeholderText: qsTr("Recovery key, only to open snapshots already kept there")
        echoMode: TextInput.Password
        selectByMouse: true
        Material.roundedScale: theme.radius
    }
    AppButton {
        objectName: "snapshotSetUp"
        visible: !snapshotDesk.ready
        enabled: snapshotDesk.doing === ""
        primary: true
        text: openKey.text.trim() === "" ? qsTr("Set Up Snapshots") : qsTr("Open These Snapshots")
        onClicked: snapshotDesk.setUp(repository.text, openKey.text)
    }

    // Where they are kept, and the newest in each place.
    Label { visible: snapshotDesk.ready; text: qsTr("Where they are kept"); font.bold: true }
    ColumnLayout {
        objectName: "snapshotPlaces"
        visible: snapshotDesk.ready
        Layout.fillWidth: true
        spacing: 6
        Place {
            name: qsTr("This computer")
            Label {
                objectName: "snapshotNewest"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: overview.newest ? qsTr("Newest: %1").arg(overview.words.named(overview.newest))
                    : snapshotDesk.listed ? qsTr("None yet: Snapshot Now takes the first.") : ""
            }
        }
        Repeater {
            model: snapshotDesk.destinations
            delegate: Place {
                id: place
                required property var modelData
                name: modelData.name
                SnapshotDestinationState {
                    Layout.fillWidth: true
                    destination: place.modelData
                    words: overview.words
                }
            }
        }
    }
    // Forgets not finished: what a place not reached yet still keeps, until the nightly run gets it done.
    Repeater {
        model: snapshotDesk.ready ? snapshotDesk.unfinishedForgets : []
        Note {
            objectName: "snapshotUnfinished"
            required property var modelData
            color: theme.colors.orange
            text: qsTr("Not forgotten at %1 yet: %n snapshot(s) still kept there, forgotten at night once it is reached.", "", modelData.snapshots.length)
                      .arg(modelData.place === "here" ? qsTr("this computer") : modelData.place)
        }
    }
    Note {
        objectName: "snapshotBackedUp"
        visible: snapshotDesk.ready
        color: snapshotDesk.backedUp ? theme.colors.muted : theme.colors.orange
        text: snapshotDesk.backedUp ? qsTr("Backed up: three copies, on two kinds of medium, one away from home.")
                                    : qsTr("Not backed up yet as three copies on two kinds of medium, one away from home: add a second disk and a place away from home under Destinations.")
    }

    // The list, with its filter.
    GridLayout {
        visible: snapshotDesk.ready
        Layout.fillWidth: true
        Layout.topMargin: 8
        columns: win.compact ? 1 : 2
        columnSpacing: 8
        TextField {
            id: filter
            objectName: "snapshotFilter"
            Layout.fillWidth: true
            placeholderText: qsTr("Filter by date, reason or id")
            selectByMouse: true
            Material.roundedScale: theme.radius
            Keys.onDownPressed: list.forceActiveFocus()
        }
        ComboBox {
            objectName: "snapshotKinds"
            Layout.fillWidth: win.compact
            // As wide as its widest choice, in every language (#298).
            implicitContentWidthPolicy: ComboBox.WidestText
            model: [qsTr("All snapshots"), qsTr("Nightly ones"), qsTr("Moment snapshots")]
            Material.roundedScale: theme.radius
            onActivated: (index) => overview.kindShown = ["", "nightly", "moment"][index]
        }
    }
    Note {
        objectName: "snapshotsNone"
        visible: snapshotDesk.ready && snapshotDesk.listed && overview.shown.length === 0
        text: snapshotDesk.snapshots.length === 0 ? qsTr("No snapshots of this library yet.") : qsTr("No snapshot fits the filter.")
    }
    Note {
        objectName: "snapshotsElsewhere"
        visible: snapshotDesk.ready && snapshotDesk.snapshots.length === 0 && snapshotDesk.otherLibraries.length > 0
        color: theme.foreground
        text: qsTr("Snapshots of other libraries are kept there: %1. From a terminal, omabook snapshot list --library <that folder> lists them, and omabook snapshot restore restores one into a new folder.").arg(snapshotDesk.otherLibraries.join(", "))
    }
    AppButton {
        objectName: "snapshotForgetChosen"
        visible: snapshotDesk.ready && overview.chosenIds.length > 0
        enabled: snapshotDesk.doing === ""
        text: qsTr("Forget %n Chosen…", "", overview.chosenIds.length)
        onClicked: overview.forgetAsked(overview.chosenIds)
    }
    ListView {
        id: list
        objectName: "snapshotList"
        visible: snapshotDesk.ready && overview.shown.length > 0
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(contentHeight, 300)
        clip: true
        model: overview.shown
        keyNavigationEnabled: true
        Keys.onReturnPressed: if (currentIndex >= 0) overview.compared(overview.shown[currentIndex])
        Keys.onEnterPressed: if (currentIndex >= 0) overview.compared(overview.shown[currentIndex])
        Keys.onSpacePressed: if (currentIndex >= 0) overview.choose(overview.shown[currentIndex].id)
        delegate: SnapshotRow {
            width: list.width
            current: ListView.isCurrentItem && list.activeFocus
            words: overview.words
            chosen: overview.chosenIds.includes(modelData.id)
            onToggled: overview.choose(modelData.id)
            onCompared: (snapshot) => overview.compared(snapshot)
            onWhole: (snapshot) => overview.whole(snapshot)
            onPicked: list.currentIndex = index
        }
    }
}
