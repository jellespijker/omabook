import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A form's "choice" of a few: a radio button for each, with what it is about
// under its words. The group is one Tab stop, the chosen button; the arrow
// keys move to the one before or after and choose it.
ColumnLayout {
    id: group
    required property var field
    property var value
    signal changed(var value)

    spacing: 0
    function takeFocus() {
        for (let i = 0; i < options.count; ++i)
            if (options.itemAt(i).checked) { options.itemAt(i).forceActiveFocus(); return }
    }
    function choose(at) {
        const option = options.itemAt((at + options.count) % options.count)
        if (!option) return
        option.forceActiveFocus(Qt.TabFocusReason)
        changed(option.modelData.value)
    }

    ButtonGroup { id: exclusive }
    Repeater {
        id: options
        model: group.field.choices
        delegate: RadioButton {
            id: option
            required property var modelData
            required property int index
            objectName: "pluginFormChoice_" + group.field.id + "_" + modelData.value
            Layout.fillWidth: true
            ButtonGroup.group: exclusive
            // Not drawn (the content below is), but it is what places the
            // circle beside the words and what names the choice.
            text: modelData.label
            Accessible.description: modelData.help || ""
            checked: group.value === modelData.value
            focusPolicy: checked ? Qt.StrongFocus : Qt.ClickFocus
            // A finger's height under fingers; tighter under a mouse.
            topPadding: win.touch ? 8 : 4
            bottomPadding: win.touch ? 8 : 4
            implicitHeight: Math.max(win.touch ? 48 : 32, implicitContentHeight + topPadding + bottomPadding)
            Keys.onUpPressed: group.choose(index - 1)
            Keys.onDownPressed: group.choose(index + 1)
            Keys.onLeftPressed: group.choose(index + (mirrored ? 1 : -1))
            Keys.onRightPressed: group.choose(index + (mirrored ? -1 : 1))
            onToggled: if (checked) group.changed(modelData.value)
            contentItem: Column {
                leftPadding: option.indicator && !option.mirrored ? option.indicator.width + option.spacing : 0
                rightPadding: option.indicator && option.mirrored ? option.indicator.width + option.spacing : 0
                spacing: 2
                Label {
                    width: option.availableWidth - parent.leftPadding - parent.rightPadding
                    text: option.modelData.label
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                }
                Label {
                    visible: text !== ""
                    width: option.availableWidth - parent.leftPadding - parent.rightPadding
                    text: option.modelData.help || ""
                    textFormat: Text.PlainText
                    color: theme.colors.muted
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
