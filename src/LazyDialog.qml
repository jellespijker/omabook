import QtQuick

// A dialog of the window, made the first time it is asked for: made with the
// window, they took two fifths of opening it and a quarter of its memory (#361).
// Written around the dialog, whose place it takes under its id:
//
//     LazyDialog { id: help; HelpOverlay {} }
//
// `open`, `close` and `opened` are the dialog's. Anything else of it is asked
// of `need()`, which makes it when there is none yet.
QtObject {
    default property Component dialog
    property var made: null
    readonly property bool opened: made !== null && made.opened

    function need() {
        if (made === null)
            made = dialog.createObject(win.contentItem)
        return made
    }
    function open() { need().open() }
    function close() {
        if (made !== null)
            made.close()
    }
}
