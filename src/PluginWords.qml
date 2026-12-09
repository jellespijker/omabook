import QtQuick

// The plain words for what a plugin brings (fields of book details), asks to
// be allowed (its permissions) and listens to (events), as the plugin manager
// and the install sheet say them (PluginsDialog); and what a plugin added
// and what needs attention, each in a line.
QtObject {
    readonly property var fieldNames: ({
        title: qsTr("title"), authors: qsTr("authors"), series: qsTr("series"), publisher: qsTr("publisher"),
        published: qsTr("date"), language: qsTr("language"), isbn: qsTr("ISBN"), description: qsTr("description"),
        tags: qsTr("tags"), cover: qsTr("cover")
    })
    // What a script plugin asked to be allowed in plugin.json, in plain
    // words; a program plugin is not held to any of it.
    readonly property var permissionNames: ({
        http: qsTr("the network"), files: qsTr("files in its own folder"), run: qsTr("programs on this computer"),
        microphone: qsTr("the microphone"), clipboard: qsTr("the clipboard, right after you use it"),
        books: qsTr("the files of the books you add: it may put its own version in place of one as it comes in, the one you added going to the trash"),
        "interface": qsTr("its own interface, which can do all the window can, such as using the network and approving plugins"),
        program: qsTr("everything you can: it is a program of its own, not held to permissions")
    })
    readonly property var eventNames: ({
        "app.started": qsTr("Omabook starts"), "library.switched": qsTr("another library is opened"),
        "book.added": qsTr("a book is added"), "book.removed": qsTr("a book is removed"),
        "book.changed": qsTr("a book's details change"), "book.opened": qsTr("a book is opened"),
        "book.closed": qsTr("a book is closed"), "page.turned": qsTr("a page is turned"),
        "lookup.finished": qsTr("a look-up has finished"), "log.changed": qsTr("its data comes from another computer")
    })
    // What a script registered, one line each.
    function addedLine(added) {
        const places = ({ library: qsTr("in the library"), reader: qsTr("while reading"), global: qsTr("anywhere") })
        switch (added.what) {
        case "source": return qsTr("A source of book details: %1").arg(added.name)
        case "catalog": return qsTr("A catalog format: %1").arg(added.name)
        // "A book format: Text books (txtbook, txtz)"
        case "format": return added.detail ? qsTr("A book format: %1 (%2)").arg(added.name).arg(added.detail) : qsTr("A book format: %1").arg(added.name)
        case "importer": return qsTr("A say in every book that is added")
        case "command":
            // "A command: Shelve it (Ctrl+R, in the library)"
            return added.key ? qsTr("A command: %1 (%2, %3)").arg(added.name).arg(added.key).arg(places[added.place] || added.place)
                             : qsTr("A command: %1 (%2)").arg(added.name).arg(places[added.place] || added.place)
        case "panel": return qsTr("A panel: %1").arg(added.name || added.place)
        case "hook": return qsTr("Runs when: %1").arg(eventNames[added.name] || added.name)
        }
        return added.name
    }

    // What needs attention (PluginTools::health), in a line.
    function healthText(issue) {
        if (issue.issue === "approval") return qsTr("%1 waits for you to approve what it may use: %2").arg(issue.name).arg(permissionText(issue.permissions))
        if (issue.issue === "broken") return qsTr("%1 stopped with an error").arg(issue.name)
        if (issue.issue === "missing") return qsTr("%1 can't find its program").arg(issue.name)
        if (issue.issue === "needs-omabook") return qsTr("%1 needs a newer Omabook than this").arg(issue.name)
        if (issue.issue === "update-needs-omabook") return qsTr("%1 has an update that waits for Omabook %2").arg(issue.name).arg(issue.needs)
        if (issue.issue === "review")
            return issue.reason === "name" ? qsTr("%1 has an update that goes by another name: review").arg(issue.name)
                                           : qsTr("%1 has an update that asks for %2: review").arg(issue.name).arg(permissionText(issue.permissions))
        if (issue.issue === "update") return qsTr("%1 has an update").arg(issue.name)
        if (issue.issue === "source") return qsTr("%1 can't be updated from where it came from").arg(issue.name)
        return qsTr("Calibre is switched off, though a Calibre library is on this computer")
    }
    function fieldList(fields) { return (fields || []).map(field => fieldNames[field] || field).join(", ") }
    function permissionText(permissions) {
        return (permissions || []).length === 0 ? qsTr("nothing beyond the library")
               : permissions.map(permission => permissionNames[permission] || permission).join(", ")
    }
}
