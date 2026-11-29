import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What plugins say of the words a card or a menu is about (#313), in
// ReadingMenu: each plugin's name and its text, as plain text.
ColumnLayout {
    id: said
    // [{plugin, tooltip}], as ReadingPluginMarks gives them.
    property var notes: []
    visible: notes.length > 0
    spacing: 6

    Repeater {
        model: said.notes
        delegate: ColumnLayout {
            required property var modelData
            Layout.fillWidth: true
            Layout.leftMargin: 6
            Layout.rightMargin: 6
            Layout.topMargin: 4
            spacing: 1
            Label {
                objectName: "pluginNoteText"
                Layout.fillWidth: true
                text: parent.modelData.tooltip
                wrapMode: Text.Wrap
                lineHeight: 1.2
                textFormat: Text.PlainText
            }
            Label {
                objectName: "pluginNoteFrom"
                Layout.fillWidth: true
                text: parent.modelData.plugin
                color: theme.colors.muted
                font.pixelSize: 12
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
        }
    }
}
