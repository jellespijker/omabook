// The part of the plugin API table (scriptapi.cpp) that reaches past the
// library: the reader, the plugin's settings, the network, its
// files, programs and sound (`omabook.audio`, #79), and the permissions that
// guard what of it a plugin may only do when it asks.

#include "scriptapi.h"

namespace ScriptApi {

// What a plugin adds to what Omabook does: sources of book details, catalog
// formats, importers (with what an importer may change, #429) and book formats.
QList<Entry> registerEntries() {
    return {
        {"metadata.register", "metadata.register({name, fields, search(book)})", "",
         "Adds a source of book details to every look-up. `fields` lists what it can bring (title, authors, series, "
         "publisher, published, language, isbn, description, tags, cover). `search` answers a list of candidates, or a "
         "promise of one: `{title, authors, series, series_index, publisher, published, language, isbn, description, "
         "tags, cover_url}`, every field optional but the title."},
        {"catalog.register", "catalog.register({format, description, make(books)})", "",
         "Adds a format to `omabook catalog --format <format>`. `make` answers the file's text, or a promise of it."},
        {"importer.register", "importer.register({name, added(book)})", "",
         "Has a say in every book that comes in. `added` answers nothing, or the details to change "
         "(`{tags: [...], series: \"...\"}`), or a promise of them; they are laid over the book's own. With the `books` "
         "permission the answer may also give `file`, one under the plugin's `data/` folder of a format the book came with "
         "(`{file: \"data/unlocked.epub\"}`): it is put in place of the book's file as any file coming in is, the one it had "
         "goes to the trash, and the reader, if it has the book open, reads it anew. Only the book that came in, and only so."},
        {"format.register", "format.register({name, extensions, claims(source), open(source), view})", "",
         "Adds a book format, read everywhere a book is: the reader, search, the command line, the AI. `extensions` are "
         "its files' (the first is what a folder or zip of it is packed as in a library). `open` answers the book: "
         "`{title, authors, series, language, description, tags, ..., cover, chapters: [{title, html, file, level}]}`, "
         "itself and not a promise; a chapter may give `markdown` or `text` in place of `html`; `cover` and `file` are names of files in "
         "the book. `claims`, which "
         "may be left out, says whether a folder or a plain archive is a book of this format. `source` is that one "
         "book's files and nothing else, good only while the call runs: `source.name`, `source.isFolder`, "
         "`source.entries()`, `source.contains(file)`, `source.text(file)`, `source.bytes(file)` (base64, or `null`), "
         "`source.resolve(fromFile, relativePath)`. A book whose every file is in this format, and in no other plugin's, is this plugin's "
         "own (`generated`), one synced from another computer included; a format Omabook reads itself (EPUB, PDF, ...) stays Omabook's. "
         "With `view`, the id of one of the plugin's views (`ui.view`), a book in it is the plugin's own kind: opening it, by key, click "
         "or touch, from search or the command line, shows that view with `args` `{book}` (as `library.list` lists it) in place of the "
         "reader, and `open` may be left out, when the book is not read anywhere as text. plugin.json's `\"formats\": [{extension, name, "
         "view}]` registers formats so before the script runs, known while the plugin is off too: a book in one then stays, and says which "
         "plugin opens it. The words `open` gives a book (a notebook's recognised ink and transcripts) are what the shelf's search, "
         "`library.search` and `omabook list` find it by too, read again whenever its file changes. plugin.json's `\"private\": "
         "[extension, ...]` keeps a format's books out of every published or shared collection; only the person lets one go, in the "
         "publish dialog or with `omabook spaces private`, and no plugin can ask to."},
    };
}

QList<Entry> laterEntries() {
    return {
        {"reader.current", "reader.current()", "",
         "Where the reader is: `{id, global_id, generated, identifiers, private, section, sections, fraction, percent}`, or `null` when no "
         "book is open. `section` counts from 0 and `sections` is how many there are; `fraction` is how far into the "
         "section (0 to 1), `percent` how far into the book, `private` whether it is of a kind a plugin keeps private."},
        {"reader.open", "reader.open(id, {section, fraction})", "",
         "Opens a book in the reader: where it was last read to, or at the place given (`section` from 0, `fraction` 0 "
         "to 1 into it)."},
        {"reader.reload", "reader.reload()", "",
         "Has the reader read the open book's file anew and stay at the same section and fraction: for a book that "
         "changed on disk. Nothing happens when no book is open. `library.replaceFile` does this by itself."},

        {"settings.get", "settings.get(key, fallback)", "",
         "A value the plugin kept, or `fallback`. It is the plugin's own "
         "storage (data/settings.json) and survives restarts."},
        {"settings.set", "settings.set(key, value)", "", "Keeps a value: anything JSON can hold."},
        {"settings.all", "settings.all()", "", "Everything the plugin kept, as one object."},
        {"settings.option", "settings.option(key)", "",
         "One of Omabook's own look settings (`cover_size`, `font_size`, "
         "`measure`, `line_height`, `paragraph_spacing`, `indent`, "
         "`margins`, `align`, `font_family`, `pages`, `sort`). These are "
         "the defaults; a book can have its own (`omabook format`)."},
        {"settings.setOption", "settings.setOption(key, value)", "", "Changes one of those; false when the value doesn't fit."},

        {"http.get", "http.get(url, {headers})", "http",
         "Fetches an http or https address; a promise of `{status, ok, text, headers, json()}`."},
        {"http.post", "http.post(url, body, {headers})", "http",
         "Posts `body` (text, or an object sent as JSON); a promise of the same answer as `get`."},

        {"files.read", "files.read(path)", "files",
         "The text of a file in the plugin's folder, or `null`. Paths are relative to that folder."},
        {"files.readBytes", "files.readBytes(path)", "files", "The bytes of a file in the plugin's folder, as an ArrayBuffer, or `null`."},
        {"files.readBase64", "files.readBase64(path)", "files", "The same as base64 text, for a picture's `data:` address."},
        {"files.write", "files.write(path, text)", "files",
         "Writes a file under the plugin's `data/` folder (`data/notes.txt`), and nowhere else: text, or bytes (an "
         "ArrayBuffer or a typed array) as they are."},
        {"files.writeBytes", "files.writeBytes(path, bytes)", "files",
         "Writes bytes under the plugin's `data/` folder: an ArrayBuffer, a typed array (`Uint8Array`), or base64 "
         "text. A file holds at most 64 MB and the folder 1 GB; a write over either throws, as does one anywhere else."},
        {"files.list", "files.list(folder)", "files", "The names in a folder of the plugin's (its own when none is given)."},
        {"files.exists", "files.exists(path)", "files", "Whether there is such a file in the plugin's folder."},
        {"files.remove", "files.remove(path)", "files",
         "Removes a file under the plugin's `data/` folder, and on the person's other computers at their next sync."},
        {"files.usage", "files.usage()", "files",
         "`{used, file, plugin}`: the bytes the `data/` folder holds now, and the most a file and the folder may hold."},
        {"files.onDemand", "files.onDemand(path, onDemand)", "files",
         "Marks a file under `data/`, or a folder of them (`\"data/recordings\"`, every file in it now and later), to go "
         "to the person's other computers only when it is opened there, for large files such as recordings: a sync "
         "carries what it is and where, not the file. `false` has it go at every sync again. The mark goes to every "
         "computer. True when it was kept."},
        {"files.status", "files.status(path)", "files",
         "`{here, elsewhere, onDemand}` of a file under `data/`: whether it is on this computer, whether the last sync "
         "saw it on another one to fetch from (an on-demand file this one lacks), and whether it travels on demand."},
        {"files.fetch", "files.fetch(path)", "files",
         "A promise of the path once the file is here: at once when it is, else fetched from the computer the last sync "
         "saw it on (or the one this one syncs with), beside the window. It rejects when it isn't there or that "
         "computer can't be reached. Fetch an on-demand file before reading or playing it."},

        {"run", "run(program, args, {input, timeout})", "run",
         "Starts a program in the plugin's folder; a promise of `{code, stdout, stderr}`. `timeout` is in seconds (30 "
         "when not given)."},
        {"audio.record", "audio.record({file, onLevel(level, elapsed), onStopped(summary)})", "microphone",
         "Records from the microphone into `file`, an Opus file under the plugin's `data/` folder "
         "(`data/recordings/monday.opus`), about 4 KB a second of speech, for hours. The first time it records "
         "while loaded, the person is asked in the window, and while it records a mark at the top of the window says "
         "so, with a button to stop it; where nobody can be asked (a command) it can't record. A promise of the "
         "recording: `{file, started, elapsed(), level(), paused(), recording(), pause(), resume(), stop()}`, "
         "`started` the moment it began (ISO, UTC) and `elapsed()` its length in milliseconds. `onLevel` hears how "
         "loud it is (0 to 1) ten times a second, for a meter. `stop()` answers the summary, `{file, started, "
         "duration, bytes, parts: [{at, started}]}`: each part is a stretch between pauses, `at` milliseconds into "
         "the recording, begun at `started`, so a moment in it is a moment of the day. When it ends otherwise (the "
         "person stopped it, the microphone went), `onStopped` is given the summary, with a `problem` when it failed. "
         "One recording at a time."},
        {"audio.play", "audio.play(file, {at, paused, onPosition(milliseconds), onEnded()})", "",
         "Plays an Opus file of the plugin's folder, from `at` milliseconds in, or holds it there with `paused: "
         "true`. Answers the player, `{file, started, duration, position(), playing(), play(), pause(), "
         "seek(milliseconds), stop()}`; `onPosition` hears where it is ten times a second while it plays, so a view "
         "can follow along (hand it to the panel with `ui.set`), and `onEnded` when it played to its end. `stop()` "
         "lets it go. At most eight at once."},
        {"audio.info", "audio.info(file)", "",
         "What an Opus file of the plugin's folder is, without playing it: `{file, started, duration, bytes}`."},
    };
}

const QList<Permission> &permissions() {
    static const QList<Permission> permissions{
        {"http", "Reach the network: `omabook.http`."},
        {"files", "Read files in its own folder and write under its `data/` folder: `omabook.files`."},
        {"run", "Start programs on this computer: `omabook.run`."},
        {"microphone", "Record from the microphone, once the person said yes in the window: `omabook.audio.record`."},
        {"clipboard", "Read and write the clipboard, right after the person did something of the plugin's: `omabook.ui.clipboard`."},
        {"books", "Put a new version of a book's file in place of the one that came in, from its importer's answer (`file`); the one it "
                  "had goes to the trash."},
    };
    return permissions;
}

} // namespace ScriptApi
