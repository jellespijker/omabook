import QtQuick

// Lending the selected book's paper copy and taking one back (#376): the two
// commands, their keys and their dialogs, made when first asked for. The
// details and the book's menu run them; anywhere else a book is shown can call
// lend(id) and takeBack(id).
Item {
    id: actions
    readonly property bool opened: lending.opened || takingBack.opened
    // What the selected book has: a copy at home to lend, and one out to take back.
    readonly property var copies: {
        backend.lending.revision
        return library.selectedId > 0 ? backend.lending.copies(library.selectedId) : []
    }
    readonly property bool lendable: copies.some(copy => copy.home)
    readonly property bool takable: copies.some(copy => !copy.home)

    // Whether a book has a copy at home, and one out.
    function canLend(id) { return backend.lending.copies(id).some(copy => copy.home) }
    function canTakeBack(id) { return backend.lending.copies(id).some(copy => !copy.home) }
    function lend(id) { if (canLend(id)) lending.need().show(id) }
    function takeBack(id) { if (canTakeBack(id)) takingBack.need().show(id) }

    Key { command: "library.lend"; when: library.visible && actions.lendable; onActivated: actions.lend(library.selectedId) }
    Key { command: "library.take_back"; when: library.visible && actions.takable; onActivated: actions.takeBack(library.selectedId) }
    LazyDialog { id: lending; LendDialog {} }
    LazyDialog { id: takingBack; TakeBackDialog {} }
}
