import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The snapshots a hub keeps for the person's other computers and hubs (#439,
// ADR 0023), on the page of its computers: each store by its computer and
// name, its size and when it was last written, and removed whole after
// asking. Nothing removes one by itself: a computer taken off the hub keeps
// its store there until it is removed here. The keys reach them through
// HubComputersPage: past its computers, Delete asks, Enter removes.
ColumnLayout {
    id: list
    // The hub, as HubDesk::hubs has it; null when there is none.
    property var hub: null
    property bool busy: false
    // The store whose removal waits for a yes, "computer/name".
    property string removing: ""
    // The store the keys are on, -1 for none.
    property int at: -1
    readonly property var stores: hub && hub.stores ? hub.stores : []
    spacing: 6

    onVisibleChanged: removing = ""

    // Asks whether to remove the store at `index`.
    function ask(index) {
        if (index >= 0 && index < stores.length && !busy)
            removing = stores[index].computer + "/" + stores[index].name
    }
    // Removes the store asked about.
    function remove() {
        const store = stores.find(one => one.computer + "/" + one.name === removing)
        removing = ""
        if (store && !busy)
            hubsDesk.removeStore(hub.host, store.computer, store.name)
    }

    Label {
        Layout.fillWidth: true
        Layout.topMargin: 8
        text: qsTr("Snapshots kept here")
        font.bold: true
    }
    Label {
        objectName: "hubStoresNone"
        visible: list.stores.length === 0
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: theme.colors.muted
        text: qsTr("The hub keeps no snapshots for other computers or hubs.")
    }
    Repeater {
        model: list.stores
        delegate: Rectangle {
            id: row
            required property var modelData
            required property int index
            readonly property string named: modelData.computer + "/" + modelData.name
            readonly property bool asking: list.removing === named
            Layout.fillWidth: true
            implicitHeight: parts.implicitHeight + 12
            radius: Math.min(4, theme.radius)
            color: index === list.at ? theme.colors.selection : "transparent"

            GridLayout {
                id: parts
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 10
                anchors.rightMargin: 6
                columns: win.compact ? 1 : 2
                columnSpacing: 10
                rowSpacing: 4
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Label {
                        objectName: "hubStore"
                        Layout.fillWidth: true
                        text: row.named
                        elide: Text.ElideRight
                    }
                    Label {
                        objectName: "hubStoreSize"
                        Layout.fillWidth: true
                        text: qsTr("%1 · last written %2").arg(Qt.locale().formattedDataSize(row.modelData.size, 1))
                                                          .arg(new Date(row.modelData.written).toLocaleString(Qt.locale(), Locale.ShortFormat))
                        color: theme.colors.muted
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                    Label {
                        objectName: "hubStoreQuestion"
                        visible: row.asking
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        color: theme.colors.orange
                        text: qsTr("Remove the snapshots the hub keeps as %1? All of them go, and nothing brings them back: %2 can't be restored from this hub any more.")
                                  .arg(row.named).arg(row.modelData.computer)
                    }
                }
                Row {
                    Layout.alignment: Qt.AlignTop
                    spacing: 6
                    AppButton {
                        objectName: "hubStoreRemove"
                        visible: !row.asking
                        enabled: !list.busy
                        text: qsTr("Remove…")
                        onClicked: list.ask(row.index)
                    }
                    AppButton {
                        objectName: "hubStoreRemoveYes"
                        visible: row.asking
                        enabled: !list.busy
                        text: qsTr("Remove")
                        onClicked: list.remove()
                    }
                    AppButton {
                        objectName: "hubStoreRemoveNo"
                        visible: row.asking
                        text: qsTr("Keep")
                        onClicked: list.removing = ""
                    }
                }
            }
        }
    }
}
