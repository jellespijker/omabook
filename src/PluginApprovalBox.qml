import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What a plugin may use only once the person says so, and the way to say so
// (PluginApproval), in its details (PluginDetail).
Rectangle {
    id: box
    property var plugin: null
    property var host
    readonly property var waits: plugin ? plugin.waits || [] : []
    objectName: "pluginApproval"
    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 24
    radius: theme.radius
    color: "transparent"
    border.color: theme.colors.orange

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8
        Label {
            objectName: "pluginApprovalText"
            Layout.fillWidth: true
            text: box.waits.length === 0 ? "" : qsTr("It doesn't run until you approve what it asks to use: %1").arg(box.host.permissionText(box.waits))
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
        AppButton {
            objectName: "pluginApprove"
            focusPolicy: Qt.TabFocus
            text: qsTr("Approve and Switch On")
            // All it asks for, as shown above and under "May use".
            onClicked: box.host.manager.approve(box.plugin.id, box.plugin.kind === "script" ? box.plugin.permissions : ["program"])
        }
    }
}
