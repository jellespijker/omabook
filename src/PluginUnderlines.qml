import QtQuick

// The words the plugins mark in the chapter one TextEdit shows (#313): a
// dotted line in the accent under them and nothing over them, so they are told
// from the graph's marks (a tint, a solid line) and from highlights (a wash of
// their colour). It lies over the text and takes no input of its own
// (PageMarks says what is under the pointer).
Item {
    id: layer
    // The TextEdit it serves.
    property TextEdit text
    // Whether they show: the reader's choice, kept (reader.plugin_marks).
    readonly property bool shown: settings.pluginMarks
    // A rectangle a line of each marked place.
    property var pieces: []

    function lay() {
        pieces = shown && text && text.textDocument ? reader.pluginMarks.rects(text.textDocument) : []
    }
    // Laid once the text is laid out: a timer of its own, which goes with this item.
    Timer { id: soon; interval: 0; onTriggered: layer.lay() }
    onShownChanged: soon.restart()
    onTextChanged: soon.restart()
    Component.onCompleted: soon.restart()
    Connections {
        target: layer.text
        function onTextChanged() { soon.restart() }
        function onContentHeightChanged() { soon.restart() }
        function onWidthChanged() { soon.restart() }
    }
    Connections {
        target: reader.pluginMarks
        function onChanged() { soon.restart() }
    }

    Repeater {
        model: layer.pieces
        delegate: HighlightLine {
            required property rect modelData
            objectName: "pluginMarkLine"
            x: modelData.x
            y: modelData.y + modelData.height - height
            width: modelData.width
            color: theme.accent
            dashes: [1, 2]
        }
    }
}
