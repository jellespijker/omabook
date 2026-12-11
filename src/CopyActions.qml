import QtQuick

// A book's paper copies in the window, beyond what its details show: adding
// and changing one (#395), and scanning photos of books for them (#400): the
// photos picked in a file dialog or dropped on the window (ScanDesk), the
// review list of the findings that wait, and where a copy a scan made was
// seen, lit in its photo; and books held up to the computer's camera (#388).
// The commands, their keys and their dialogs, made when first asked for.
Item {
    id: actions
    readonly property bool opened: editor.opened || review.opened || where.opened || camera.opened
    readonly property bool reviewing: review.opened

    // A paper copy of a book changed, or with no copy named one added.
    function edit(book, copy) { if (book > 0) editor.need().show(book, copy) }
    function scan() { backend.scans.pickPhotos() }
    // Photos of shelves, read for the titles on the spines (#385).
    function scanSpines() { backend.scans.pickPhotos(true) }
    function showReview() { review.need().show() }
    // Books held up to the computer's camera one by one (#388).
    function scanCamera() { camera.need().show() }
    // The copy, as CopyDesk.of lists it, in the photo it was seen in.
    function showWhere(copy) { if (copy) where.need().show(copy) }

    Key {
        command: "library.copy_add"
        when: !win.inReader && !win.graphShown && !win.chronologyShown
        onActivated: actions.edit(win.selectedBookId(), null)
    }
    Key { command: "library.scan"; when: library.visible; onActivated: actions.scan() }
    Key { command: "library.scan_spines"; when: library.visible; onActivated: actions.scanSpines() }
    Key { command: "library.scan_review"; when: library.visible; onActivated: actions.showReview() }
    Key { command: "library.scan_camera"; when: library.visible; onActivated: actions.scanCamera() }
    LazyDialog { id: editor; CopyDialog {} }
    LazyDialog { id: review; ScanReviewDialog {} }
    LazyDialog { id: where; ScanWhereDialog {} }
    // A scan of the books held up to the camera is said, and put to the person, as one of photos is.
    LazyDialog {
        id: camera
        ScanCameraDialog {
            onScanned: (scan, said, waits) => {
                backend.say(said)
                if (waits)
                    actions.showReview()
            }
        }
    }

    // How a scan went is said once; what it could not settle is put to the person at once.
    Connections {
        target: backend.scans
        function onScanned(scan, said, waits) {
            backend.say(said)
            if (waits)
                actions.showReview()
        }
    }
}
