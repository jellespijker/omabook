import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The snapshots a hub keeps for the person's other computers and hubs (#439,
// ADR 0023), on the page of its computers: each store by its computer and
// name, its size and when it was last written, and removed whole after
// asking. Nothing removes one by itself: a computer taken off the hub keeps
// its store there until it is removed here.
ColumnLayout {
    id: list
    // The hub, as HubDesk::hubs has it; null when there is none.
    property var hub: null
    property bool busy: false
    // The store whose removal waits for a yes, "computer/name".
    property string removing: ""
    readonly property var stores: hub && hub.stores ? hub.stores : []
    spacing: 6

    onVisibleChanged: removing = ""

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
        delegate: GridLayout {
            id: row
            required property var modelData
            readonly property string named: modelData.computer + "/" + modelData.name
            readonly property bool asking: list.removing === named
            Layout.fillWidth: true
            Layout.leftMargin: 10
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
                    onClicked: list.removing = row.named
                }
                AppButton {
                    objectName: "hubStoreRemoveYes"
                    visible: row.asking
                    enabled: !list.busy
                    text: qsTr("Remove")
                    onClicked: {
                        list.removing = ""
                        hubsDesk.removeStore(list.hub.host, row.modelData.computer, row.modelData.name)
                    }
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
