import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Omabook

ApplicationWindow {
    id: win
    objectName: "window"
    width: 1180
    height: 780
    // The smallest window Omabook is laid out for: a narrow column on a
    // tiled screen, or a short strip of one. Everything below is reachable
    // at this size; tests/layout_tests.cpp looks at it.
    minimumWidth: 420
    minimumHeight: 360
    visible: true
    title: reader.open ? reader.title + " · Omabook" : "Omabook"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    // Which way an open book's pages follow each other: as the book says, else as the window reads (#232).
    readonly property bool pagesRightToLeft: reader.format.pageDirection === Qt.LayoutDirectionAuto ? rightToLeft
                                             : reader.format.pageDirection === Qt.RightToLeft

    // How much room the window has, by name. A tiling desktop hands it every
    // shape there is, so what is shown is decided by these and not by a
    // number of pixels written where it happens to be needed.
    //
    //   compact   narrower than 700: one thing at a time. Dialogs go edge to
    //             edge with less padding, a dialog of two halves shows one
    //             (the help's pages along its top, a plugin's details in
    //             place of the list), rows of fields stack.
    //   medium    700 to 899: everything in its own words, one column.
    //   expanded  900 and wider: room for two things side by side, as the
    //             plugin manager's list and details are.
    //   low       shorter than 520, at any width: what stacks takes fewer
    //             rows (one row of filter chips, a smaller cover over the
    //             details, dialogs to the window's edge).
    //
    // Two things are measured instead, because a size class can't know
    // them. The library's header drops and folds its parts in a fixed order
    // until the words it holds fit (see LibraryView.qml): how long they are
    // depends on the language. And a pane has its place beside the shelf or
    // the page for as long as that keeps `contentFloor`, and lies over it
    // when it wouldn't (see SidePane.qml): a pane's width is the reader's
    // own choice.
    readonly property string sizeClass: width < 700 ? "compact" : width < 900 ? "medium" : "expanded"
    readonly property bool compact: sizeClass === "compact"
    readonly property bool medium: sizeClass === "medium"
    readonly property bool expanded: sizeClass === "expanded"
    readonly property bool low: height < 520
    // The least width a shelf or a page keeps with a pane beside it.
    readonly property real contentFloor: 440
    // The least width the page has for two pages side by side. It is the
    // page's own width that is held against it, not the window's: a pane
    // beside the page takes from the one and not the other.
    readonly property real spreadFloor: 900
    // The space kept between a dialog and the window's edge.
    readonly property real dialogEdge: compact || low ? 8 : 24
    // The window shows the shelf, or the book that is open, opening, or failed to open.
    readonly property bool inReader: reader.open || reader.loading || reader.error !== ""
    // Single keys are shortcuts only while nothing is being typed and no dialog is up.
    readonly property bool typing: {
        const item = activeFocusItem
        return !!item && (item instanceof TextInput || (item instanceof TextEdit && !item.readOnly))
    }
    // Buttons for what the keyboard does appear where there is a touchscreen,
    // or as soon as the window is touched.
    property bool touchSeen: false
    readonly property bool touch: touchscreen || touchSeen
    readonly property bool dialogOpen: library.popupOpen || help.opened || edit.opened || lookup.opened || prefs.opened || removal.opened
                                       || libraries.opened || pluginList.opened || pluginAsk.opened || aiSettings.opened
                                       || aiUpdate.opened || tidyUp.opened || readingStats.opened || loansPanel.opened || readingSites.opened || phones.opened || snapshotsPanel.opened || hubs.opened || graphBuild.opened || askLibrary.opened || changeIt.opened
                                       || collectionEditor.opened || commandMenu.opened || publishing.opened || subscribing.opened
                                       || (!!readerLoader.item && readerLoader.item.popupOpen) || tour.running
                                       || (!!graphLoader.item && graphLoader.item.popupOpen)
                                       || aiSearch.opened || chronologyLayer.popupOpen || loanActions.opened
    readonly property bool keys: !typing && !dialogOpen
    // Escape closes a message that waits for it, before it does anything else (Toast.qml).
    readonly property bool messageTakesEscape: toast.stays && keys

    // Whether anything is being worked on, and what where it can't be seen (Working.qml).
    readonly property bool working: work.busy
    readonly property string workingUnseen: work.unseen
    Working { id: work; reading: readerLoader.item; shelf: library }
    function editBook(id) { if (id > 0) edit.need().show(id) }
    // A paper copy of a book changed, or with no copy named one added (#395).
    function editCopy(book, copy) { if (book > 0) copyEditor.need().show(book, copy) }
    function newBook() { edit.need().showNew() }
    function lookUpBook(id) { if (id > 0) lookup.need().show(id) }
    function removeBook(id) { if (id !== 0) removal.show(id) }
    function showLibraries() { libraries.open() }
    // The knowledge graph in place of the shelf: of one book, or of the
    // whole library when no book is named.
    property bool graphShown: false
    // The chronology (ChronologyLayer.qml) in place of all of them.
    readonly property bool chronologyShown: chronologyLayer.shown
    function showGraph(bookId) {
        graphLoader.active = true
        graphShown = true
        if (bookId > 0) graphLoader.item.showBook(bookId)
        else graphLoader.item.showLibrary()
        graphLoader.item.takeFocus()
    }
    // The graph a plugin asked for (omabook.ui.showGraph): of a book, else
    // of a scope, which may be a world of the plugin's own. Beside the
    // page while a book is open, in place of the shelf otherwise.
    function showGraphOf(scope, bookId) {
        if (win.inReader && readerLoader.item) {
            readerLoader.item.showGraphOf(scope, bookId)
            return
        }
        graphLoader.active = true
        graphShown = true
        if (bookId > 0) graphLoader.item.showBook(bookId)
        else graphLoader.item.showScope(scope)
        graphLoader.item.takeFocus()
    }
    function resizePane(steps) {
        if (win.inReader && readerLoader.item) readerLoader.item.resizePane(steps)
        else if (win.graphShown && graphLoader.item) graphLoader.item.resizePane(steps)
        else library.resizePane(steps)
    }
    function showSettings() { prefs.open() }
    function showAiSettings() { aiSettings.open() }
    function showHelp() { help.need().show() }
    // The tour of the window ("tour"), or of what a release brought ("news"
    // since the version last seen, "allnews" for the newest again).
    readonly property bool touring: tour.running
    function startTour(what) { return tour.start(what) }
    // The shelf behind the page never keeps the keyboard while a book is
    // read: a window resized lays the shelf out anew, which can hand the
    // keyboard back to it, and the page's keys would stop answering.
    onActiveFocusItemChanged: if (inReader && within(library, activeFocusItem)) Qt.callLater(restoreFocus)
    // Whether an item is this one or inside it.
    function within(outer, item) {
        for (let at = item; at; at = at.parent)
            if (at === outer) return true
        return false
    }
    // The keyboard, back with the shelf or the page.
    function restoreFocus() {
        if (win.chronologyShown) chronologyLayer.takeFocus()
        else if (win.inReader && readerLoader.item && readerLoader.item.content) readerLoader.item.content.forceActiveFocus()
        else if (win.graphShown && graphLoader.item) graphLoader.item.takeFocus()
        else if (pluginViews.visible) pluginViews.takeFocus()
        else library.takeFocus()
    }
    // The item with that objectName, if it is on screen: what the tour points at.
    function shown(name, from) {
        const item = from || win.contentItem
        if (item.objectName === name && item.visible && item.width > 0 && item.height > 0)
            return item
        const children = item.children
        for (let i = 0; i < children.length; ++i) {
            const found = shown(name, children[i])
            if (found)
                return found
        }
        return null
    }
    // A pane the tour can open to point at, and close again after.
    function canReveal(name) {
        return win.inReader && reader.open && !!readerLoader.item && (name === "assistantPane" || name === "contents")
    }
    function reveal(name, yes) {
        if (!canReveal(name)) return
        if (name === "assistantPane") readerLoader.item.showAssistant = yes
        else readerLoader.item.showIndex = yes
    }
    // Every Key in the window. The help runs a command through the Key that
    // is its place right now, so what a command does is written once.
    function keysUnder(item, found) {
        if (item.command !== undefined && item.when !== undefined && typeof item.activated === "function")
            found.push(item)
        const children = item.children
        for (let i = 0; i < children.length; ++i)
            keysUnder(children[i], found)
        return found
    }
    function runnableCommands() {
        const commands = {}
        for (const key of keysUnder(win.contentItem, []))
            if (key.when) commands[key.command] = true
        return commands
    }
    function run(command) {
        const key = keysUnder(win.contentItem, []).find(key => key.command === command && key.when)
        if (key) key.activated()
        return !!key
    }
    function showPlugins() { pluginList.open() }
    // The plugin at this address, fetched and shown for a yes or a no, as the plugins' own install does.
    function installPlugin(address) { pluginList.open(); backend.pluginManager.lookUp(address) }
    // What can be done here, as a list for a pointer or a finger (see
    // CommandMenu.qml): "library", "book", "reader" or "graph"; beside `at`
    // when it is given, and the keyboard back to `focusAfter` before it runs.
    function showMenu(kind, at, focusAfter) { commandMenu.show(kind, at, focusAfter) }
    // The book selected on the shelf; below zero for a plugin's entry.
    function selectedBookId() { return library.selectedId }
    function showTidy() { tidyUp.need().show("") }
    // Only the tidy's pass that sorts books into collections.
    function showCollectionSort() { tidyUp.need().show("collections") }
    // A new collection, its rule filled in when one is given; or one to change.
    function newCollection(rule, parent) { collectionEditor.need().create(rule, parent || 0) }
    function editCollection(id) { if (id) collectionEditor.need().change(id) }
    // A collection published for others (the one shown when none is named), and one of theirs subscribed to.
    function showPublish(id) { publishing.show(id || backend.collection) }
    function showSubscribe() { subscribing.show() }
    function showReadingSites() { readingSites.open() }
    function showPhones() { phones.open() }
    function showSnapshots() { snapshotsPanel.open() }
    function showHubs() { hubs.open() }
    function showThemes() { if (theme.themes) themePicker.open() }
    function showGraphBuild(id) { graphBuild.need().show(id) }
    function showAiUpdate(id) { aiUpdate.show(id) }
    function showAskLibrary() { askLibrary.open() }
    // The AI finds books for a question (a leading "?" is let go of).
    function showAiSearch(question) { aiSearch.ask(question) }
    // A book on the shelf, selected: one the search hides shows again.
    function selectOnShelf(bookId) {
        if (backend.books.rowOf(bookId) < 0) backend.books.query = ""
        if (backend.books.rowOf(bookId) < 0) backend.collection = 0
        library.select(bookId)
        library.takeFocus()
    }
    // What found a book through what is known of it (BookListModel::knownFor):
    // that thing in the book's graph, or the moment it was learned, its words lit.
    function showFound(known) {
        if (!known || !known.node) return
        showGraph(known.bookId)
        graphLoader.item.showThing(known.node)
    }
    function goToFound(known) {
        if (!known || !known.node) return
        if (!(known.metIn > 0) || !known.readable) {
            showFound(known)
            return
        }
        graphLoader.active = true
        graphLoader.item.go({ bookId: known.metIn, section: known.section, fraction: known.fraction, anchor: known.anchor })
    }
    function showSuggestions() {
        askLibrary.open()
        librarian.suggest()
    }

    Key { command: "global.help"; onActivated: help.opened ? help.close() : help.need().show() }
    // The help closes on the key that opened it, though it is a dialog.
    Shortcut { sequences: ["?", "F1"]; enabled: help.opened; onActivated: help.close() }
    Key { command: "global.quit"; onActivated: Qt.quit() }
    Key { command: "global.settings"; onActivated: prefs.open() }
    StyleDescribeKey { reading: readerLoader.item }
    Key {
        command: "library.copy_add"
        when: !win.inReader && !win.graphShown && !win.chronologyShown
        onActivated: win.editCopy(win.selectedBookId(), null)
    }
    Key { command: "global.change"; onActivated: changeIt.open() }
    // The pane that is open beside the shelf or the page, wider or narrower.
    Key { command: "global.pane_wider"; onActivated: win.resizePane(1) }
    Key { command: "global.pane_narrower"; onActivated: win.resizePane(-1) }
    Key { command: "library.publish"; when: library.visible && backend.collections.length > 0; onActivated: win.showPublish(0) }
    Key { command: "library.subscribe"; when: library.visible; onActivated: win.showSubscribe() }
    // Shift+R, as over a book, stops a plugin reading aloud over the library (#147) while one does.
    Key { command: "library.stats"; when: library.visible && !backend.audio.speaking; onActivated: readingStats.need().show() }
    Key { command: "reader.read_aloud_stop"; when: !win.inReader && backend.audio.speaking; onActivated: backend.audio.stopSpeaking() }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        // The plugins hear which book is selected, and say when the graph
        // should be shown.
        Binding { target: backend.scripts; property: "selectedBook"; value: library.selectedId }
        Connections {
            target: backend.scripts
            function onGraphRequested(scope, book) { win.showGraphOf(scope, book) }
        }

        // What script plugins add to the keyboard, each in the place it
        // says it belongs, run for the book that is selected or open.
        Repeater {
            model: custom.pluginCommands
            delegate: Key {
                required property var modelData
                command: modelData.id
                when: modelData.place === "view" ? pluginViews.keysOf !== "" && modelData.id.startsWith("view." + pluginViews.keysOf + ":")
                                                 : modelData.place === "global" || (modelData.place === "reader") === win.inReader
                onActivated: backend.scripts.run(modelData.id, win.inReader ? reader.bookId : library.selectedId)
            }
        }

        LibraryView {
            id: library
            objectName: "library"
            anchors.fill: parent
            visible: !win.inReader && !win.graphShown && !win.chronologyShown && !pluginViews.visible
            active: visible && win.keys
        }

        // The knowledge graph, built the first time it is asked for. It
        // stays up behind a book opened from it, to come back to.
        Loader {
            id: graphLoader
            anchors.fill: parent
            active: false
            visible: win.graphShown && !win.inReader && !win.chronologyShown
            sourceComponent: GraphPane {
                objectName: "libraryGraph"
                active: visible && win.keys
                onVisibleChanged: if (visible) graphFocus.restart()
                onDone: {
                    win.graphShown = false
                    library.takeFocus()
                }
                // Once the reader has let go of the keyboard.
                Timer {
                    id: graphFocus
                    interval: 0
                    onTriggered: if (win.graphShown && !win.inReader) graphLoader.item.takeFocus()
                }
            }
        }

        // A plugin's view in place of the shelf, and where a plugin's asking for one goes.
        PluginViewLayer { id: pluginViews; objectName: "pluginViews"; anchors.fill: parent }
        // The reader is built when the first book opens, so the shelf is up at once.
        Loader {
            id: readerLoader
            anchors.fill: parent
            active: false
            visible: win.inReader && !win.chronologyShown
            sourceComponent: ReaderView { active: win.inReader && win.keys && !win.chronologyShown }
        }
        ReadAloudBar {
            inLibrary: true
            z: 2
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16
        }
        // Which tenant of the graph the graph and the chronology show (TenantChoice).
        GraphTenants { id: graphTenants; objectName: "graphTenants"; source: backend }
        ChronologyLayer {
            id: chronologyLayer
            objectName: "chronologyLayer"
            anchors.fill: parent
        }
        Connections {
            target: reader
            function onLoadingChanged() { if (win.inReader) readerLoader.active = true }
            function onBookChanged() {
                if (reader.open) readerLoader.active = true
                else library.takeFocus()
            }
        }

        PointHandler {
            acceptedDevices: PointerDevice.TouchScreen
            onActiveChanged: if (active) win.touchSeen = true
        }

        DropArea {
            anchors.fill: parent
            enabled: !win.inReader
            // A shared collection's file is offered for subscribing to; books are added.
            onDropped: (drop) => { if (drop.hasUrls) backend.addUrls(backend.spaces.takeSpaces(drop.urls)) }
        }

        // config.json that can't be read, said at the top (SettingsProblem.qml).
        SettingsProblem {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 12
        }

        // What just happened, said once at the bottom (Toast.qml).
        Toast {
            id: toast
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 24
        }

        // A Calibre library found on this computer, offered for import.
        CalibreOffer {
            id: calibreOffer
            visible: offered && !win.inReader
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: toast.visible ? toast.top : parent.bottom
            anchors.bottomMargin: toast.visible ? 12 : 24
        }

        // Crash reports, said once in a build that can send them (#18, ReportsNote.qml).
        Loader {
            id: reportsNote
            readonly property Item below: calibreOffer.visible ? calibreOffer : toast.visible ? toast : null
            source: typeof reportsDesk !== "undefined" && reportsDesk.noticeOffered && !win.inReader ? "ReportsNote.qml" : ""
            anchors { horizontalCenter: parent.horizontalCenter; bottom: below ? below.top : parent.bottom; bottomMargin: below ? 12 : 24 }
        }
        // A hub whose background work has stopped (#329, HubTroubleNote.qml).
        Loader {
            id: hubTrouble
            readonly property Item below: reportsNote.item ? reportsNote : reportsNote.below
            source: typeof hubsDesk !== "undefined" && hubsDesk.troubles.length > 0 && !win.inReader ? "HubTroubleNote.qml" : ""
            anchors { horizontalCenter: parent.horizontalCenter; bottom: below ? below.top : parent.bottom; bottomMargin: below ? 12 : 24 }
        }
        // The tour, offered once, above whatever else is being said.
        TourNote {
            readonly property Item below: hubTrouble.item ? hubTrouble : hubTrouble.below
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: below ? below.top : parent.bottom
            anchors.bottomMargin: below ? 12 : 24
        }
        // Work that goes on with its own dialog or pane closed still shows:
        // a line along the top of the window for as long as anything is at
        // work, and in a corner, in words, what it is.
        ProgressBar {
            objectName: "workingBar"
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 2
            z: 50
            visible: win.working
            indeterminate: visible
        }
        Rectangle {
            objectName: "workingNote"
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 12
            z: 50
            visible: win.workingUnseen !== ""
            width: workingSign.width + 20
            height: workingSign.height + 12
            radius: Math.min(4, theme.radius)
            color: theme.background
            border.color: theme.colors.selection
            Thinking {
                id: workingSign
                anchors.centerIn: parent
                active: parent.visible
                room: win.width - 44
                text: win.workingUnseen
            }
        }
        TourOverlay {
            id: tour
            anchors.fill: parent
        }
    }

    LazyDialog { id: help; HelpOverlay {} }
    CommandMenu { id: commandMenu }
    LazyDialog { id: edit; EditDialog {} }
    LazyDialog { id: copyEditor; CopyDialog {} }
    LazyDialog { id: lookup; LookupDialog {} }
    LazyDialog { id: prefs; SettingsDialog {} }
    LazyDialog { id: libraries; LibrariesPopup {} }
    LazyDialog { id: pluginList; PluginsDialog {} }
    PluginAsk { id: pluginAsk }
    PluginForm { id: pluginForm }
    LazyDialog { id: tidyUp; TidyDialog {} }
    LazyDialog { id: readingStats; ReadingStatsDialog {} }
    LazyDialog { id: loansPanel; LoansDialog {} }
    Key { command: "library.loans"; when: library.visible; onActivated: loansPanel.need().show() }
    LazyDialog { id: collectionEditor; CollectionDialog {} }
    PublishDialog { id: publishing }
    SubscribeDialog { id: subscribing }
    LazyDialog { id: readingSites; ReadingSitesDialog {} }
    LazyDialog { id: phones; PhonesDialog {} }
    Key { command: "library.devices"; when: library.visible; onActivated: phones.open() }
    LazyDialog { id: snapshotsPanel; SnapshotsDialog {} }
    Key { command: "library.snapshots"; when: library.visible; onActivated: snapshotsPanel.open() }
    LazyDialog { id: hubs; HubsDialog {} }
    Key { command: "library.hubs"; when: library.visible; onActivated: hubs.open() }
    LazyDialog { id: aiSettings; AiSettingsDialog {} }
    ThemePicker { id: themePicker }
    LazyDialog { id: graphBuild; GraphBuildDialog {} }
    AiUpdateLayer { id: aiUpdate }
    LazyDialog { id: askLibrary; AskLibraryDialog {} }
    AiSearchDialog {
        id: aiSearch
        objectName: "aiSearch"
    }
    LazyDialog { id: changeIt; ChangeItDialog {} }

    RemovalDialog { id: removal }
    LoanActions { id: loanActions }
    VoiceInstallDialog {}
    RecordingMark { id: recordingMark; devices: backend.audio; dictation: backend.dictation }
    TranscribingMark { desk: backend.transcripts; selected: library.selectedId; offset: recordingMark.shown ? recordingMark.height + 16 : 8 }
}
