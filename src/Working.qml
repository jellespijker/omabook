import QtQuick

// Whether anything is being worked on (Main.qml shows a line while it is), and
// what, where it can't be seen.
QtObject {
    id: work
    // The reader and the shelf, to know what of the work is in view.
    property Item reading: null
    property Item shelf: null

    // The AI, a catalog, an import, the graph.
    readonly property bool busy: backend.busy || backend.searching || librarian.busy || librarian.answering
                                 || librarian.changing || assistant.busy || assistant.graphBusy
                                 || backend.graphJobs.busy || backend.graphJobs.planning || backend.aiUpdates.busy
                                 || backend.styles.describing !== 0 || librarian.sites.working || backend.scans.busy
    // A book's description is in view in the details of that book.
    readonly property bool describingInView: !!shelf && shelf.visible && (shelf.detailsFit ? shelf.showDetails : shelf.detailsOver)
                                             && shelf.selectedId === backend.styles.describing
    // What is at work with its dialog or pane closed; empty when everything at work is in view.
    readonly property string unseen: {
        translator.language
        if (librarian.answering && !askLibrary.opened) return qsTr("The AI is answering about your library…")
        if (librarian.changing && !changeIt.opened) return qsTr("The AI is changing Omabook…")
        if (librarian.busy && !tidyUp.opened) return qsTr("Looking the library over…")
        if (backend.graphJobs.busy && !graphBuild.opened) return qsTr("Building the knowledge graph…")
        if (assistant.busy && !(win.inReader && !!reading && reading.showAssistant)) return qsTr("The AI is answering…")
        if (librarian.sites.working && !readingSites.opened) return qsTr("Syncing with your reading sites…")
        if (backend.styles.describing !== 0 && !describingInView)
            return qsTr("The AI is describing how “%1” is written…").arg(backend.styles.describingTitle)
        if (assistant.graphBusy) return qsTr("Noting what you have read…")
        if (backend.scans.busy && !copyActions.reviewing) return qsTr("Reading the photos for books…")
        return ""
    }
}
