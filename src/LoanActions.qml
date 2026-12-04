import QtQuick

// Lending the selected book's paper copy, taking one back (#376) and writing
// one off that is not coming back (#407): the commands, their keys and their
// dialogs, made when first asked for. The details and the book's menu run
// them; anywhere else a book is shown can call lend(id), takeBack(id) and
// writeOff(id), and correct(loan) where a loan is (#411).
Item {
    id: actions
    readonly property bool opened: lending.opened || takingBack.opened || writingOff.opened || correcting.opened
    // What the selected book has: a copy at home to lend, and one out to take back.
    readonly property var copies: {
        backend.lending.revision
        return library.selectedId > 0 ? backend.lending.copies(library.selectedId) : []
    }
    readonly property bool lendable: copies.some(copy => copy.home)
    readonly property bool takable: copies.some(copy => !copy.home)

    // Whether a book has a copy at home (to lend), and one out (to take back or write off).
    function hasCopyHome(id) { return backend.lending.copies(id).some(copy => copy.home) }
    function hasCopyOut(id) { return backend.lending.copies(id).some(copy => !copy.home) }
    // A copy, or a loan, chosen beforehand (a library card's) is the one the dialog starts on.
    function lend(id, copy) { if (hasCopyHome(id)) lending.need().show(id, copy) }
    function takeBack(id, loan) { if (hasCopyOut(id)) takingBack.need().show(id, loan) }
    // A copy out that is not coming back: asks, then writes its loan off.
    function writeOff(id, loan) { if (hasCopyOut(id)) writingOff.need().show(id, loan) }
    // A loan put right, or taken out of the history.
    function correct(loan) { if (loan) correcting.need().show(loan) }

    Key { command: "library.lend"; when: library.visible && actions.lendable; onActivated: actions.lend(library.selectedId) }
    Key { command: "library.take_back"; when: library.visible && actions.takable; onActivated: actions.takeBack(library.selectedId) }
    Key { command: "library.write_off"; when: library.visible && actions.takable; onActivated: actions.writeOff(library.selectedId) }
    LazyDialog { id: lending; LendDialog {} }
    LazyDialog { id: takingBack; TakeBackDialog {} }
    LazyDialog { id: writingOff; TakeBackDialog { notComingBack: true } }
    LazyDialog { id: correcting; LoanEditDialog {} }
}
