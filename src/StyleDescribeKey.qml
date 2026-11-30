import QtQuick

// The key that has a book described (#343): the one selected on the shelf, or
// the one being read. It always answers (StyleDesk.toggle). The graph and the
// chronology have the same key for their own, so it is not theirs.
Key {
    command: "library.style_describe"
    when: !win.graphShown && !win.chronologyShown && !(win.inReader && !!reading && reading.mapping)
    // The reader, once there is one.
    property Item reading: null
    onActivated: backend.styles.toggle(win.inReader ? reader.bookId : win.selectedBookId(),
                                       (custom.keyText[command] || "").split("  ")[0])
}
