import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A form's "multi" field: a box to tick for each choice. Choices that name a
// group stand beside its name (under it in a narrow window), in the order the
// groups are first named, the ones without a group first. What a choice is
// about is told beside it: under the pointer, with the keyboard on it, and
// after a long press, which ticks nothing.
ColumnLayout {
    id: ticks
    required property var field
    property var value: []
    readonly property var groups: {
        const names = [""]
        for (const choice of field.choices || [])
            if (names.indexOf(choice.group || "") < 0) names.push(choice.group || "")
        return names.map(name => ({name: name, choices: (field.choices || []).filter(choice => (choice.group || "") === name)}))
                    .filter(group => group.choices.length > 0)
    }
    // As wide as the widest group name, so a name isn't broken within a word
    // and the boxes line up.
    property real nameWidth: 80
    signal changed(var values)

    spacing: 0
    function takeFocus() {
        const group = sections.itemAt(0)
        if (group) group.first().forceActiveFocus()
    }

    Repeater {
        id: sections
        model: ticks.groups
        delegate: GridLayout {
            id: section
            required property var modelData
            Layout.fillWidth: true
            columns: win.compact || modelData.name === "" ? 1 : 2
            columnSpacing: 8
            rowSpacing: 0
            function first() { return boxes.itemAt(0) }
            Label {
                visible: text !== ""
                Layout.preferredWidth: ticks.nameWidth
                onImplicitWidthChanged: ticks.nameWidth = Math.max(ticks.nameWidth, Math.min(160, Math.ceil(implicitWidth)))
                Layout.fillWidth: win.compact
                Layout.alignment: Qt.AlignTop
                Layout.minimumHeight: win.compact ? 24 : win.touch ? 48 : 36
                verticalAlignment: Text.AlignVCenter
                text: section.modelData.name
                textFormat: Text.PlainText
                color: theme.colors.muted
                font.pixelSize: 12
                font.bold: true
                wrapMode: Text.Wrap
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    id: boxes
                    model: section.modelData.choices
                    delegate: CheckBox {
                        id: box
                        required property var modelData
                        // Pressed long, until it is pressed again or left.
                        property bool held: false
                        readonly property bool telling: (modelData.help || "") !== "" && (hovered || visualFocus || held)
                        objectName: "pluginFormTick_" + ticks.field.id + "_" + modelData.value
                        text: modelData.label
                        Accessible.description: modelData.help || ""
                        checked: ticks.value.indexOf(modelData.value) >= 0
                        implicitHeight: win.touch ? 48 : 36
                        // One of its own: the window's shared one doesn't
                        // reliably show for the keyboard.
                        ToolTip {
                            id: told
                            objectName: "pluginFormTold_" + ticks.field.id + "_" + box.modelData.value
                            visible: box.telling
                            text: box.modelData.help || ""
                            delay: box.visualFocus || box.held ? 0 : 600
                            width: Math.min(implicitWidth, 360, win.width - 2 * margins)
                            // In the theme's own colors, so it reads in any.
                            contentItem: Label {
                                text: told.text
                                textFormat: Text.PlainText
                                color: theme.foreground
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                            }
                            background: Rectangle {
                                color: theme.background
                                border.color: theme.colors.muted
                                radius: theme.radius
                            }
                        }
                        onPressed: held = false
                        onPressAndHold: held = true
                        onActiveFocusChanged: if (!activeFocus) held = false
                        onToggled: {
                            const now = ticks.value.filter(value => value !== modelData.value)
                            if (checked) now.push(modelData.value)
                            ticks.changed(now)
                        }
                    }
                }
            }
        }
    }
}
