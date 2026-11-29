// The part of the plugin API table (scriptapi.cpp) that is the window:
// `omabook.ui`, what a plugin puts there (panels, views, launchers) and what
// it asks there (scriptui.js).

#include "scriptapi.h"

namespace ScriptApi {

namespace {

// What a plugin asks the person, and in which language.
QList<Entry> askingEntries() {
    return {
        {"ui.language", "ui.language()", "",
         "The language Omabook's own words are in, as a code such as `\"en\"`, `\"nl\"` or `\"es-MX\"`, for a plugin "
         "that says its forms, questions and views in the person's language. Ask when you build what you show, as it can "
         "change while Omabook runs; fall back to English for one you don't have."},
        {"ui.ask", "ui.ask({title, placeholder, text})", "",
         "Asks the reader for words in a small dialog: `title` is the question, `text` what is filled in to start with. "
         "A promise of what they typed, or of `null` when they left it (Escape) or there is no window to ask in (a "
         "command). Questions are put one at a time."},
        {"ui.form", "ui.form({title, intro, accept, fields})", "",
         "Asks the reader to fill in a form, drawn by Omabook in its own style and language, for the keyboard and for "
         "fingers. `intro` is a few words under the title, `accept` the caption of the button that sends it (Done when "
         "not given). Each field is `{id, label, type, help, value, ...}`, where `type` is `text` (one line; "
         "`placeholder`), `textarea` (several), `choice` (one of `choices`), `multi` (any number of `choices`, its value a "
         "list), `number` (with `min`, `max`, `step`) or `toggle` (true or false). A choice is a string, or `{value, "
         "label, help}`. `required: true` keeps the form from being sent while that field is empty, and `when: {other: "
         "value or [values]}` shows a field only while a field above it has one of those values. A promise of `{id: "
         "value}` for every field, each of its type and within its bounds (a hidden field at its starting value), or of "
         "`null` when the reader left it (Escape) or there is no window (a command). With no fields it asks to confirm: "
         "`{}` for yes. A form that can't be drawn (no title, two fields with one id, a choice with nothing to choose) "
         "throws at once. Forms and questions are put "
         "one at a time."},
    };
}

} // namespace

QList<Entry> uiEntries() {
    return QList<Entry>{
               {"ui.panel", "ui.panel({place, title, width, source, when})", "",
                "Puts a QML file of the plugin's folder (a `.qml` file, not in `data/` and not hidden) in the window: `place` is "
                "`library.side` or `reader.side`. A plugin with QML files stays off until the person approves its interface. With `when: "
                "\"generated\"` it is only there, and only takes room, while a book this plugin made is open or selected. "
                "The panel sees what a view sees (`backend`, `reader`, `theme`, ...) and what the script set as "
                "`backend.scripts.data[\"<plugin>\"]`. It calls the script three ways: "
                "`backend.scripts.call(\"<plugin>\", \"fn\", [args])` answers at once what `fn` returned; "
                "`backend.scripts.request(\"<plugin>\", \"fn\", [args])` answers a number, and the signal "
                "`answered(number, result, error)` comes when `fn`, or the promise it returned, is done; "
                "`backend.scripts.run(\"<plugin>:<command id>\", bookId)` runs a command."},
               {"ui.setVisible", "ui.setVisible(source, visible)", "",
                "Hides one of the plugin's panels, by the file it was given as, or shows it again. A hidden panel takes no room."},
               {"ui.view", "ui.view({id, title, source, key, width})", "",
                "Gives the plugin a view of its own (#77): a QML file of its folder, as a panel's is, shown in place of the "
                "shelf, or beside the page while a book is open, where it is a pane as wide as the reader drags it (`width`, "
                "480 when not given, is the width it comes with). Omabook puts it under a header with the way back, its "
                "`title` and a ⋯ of what can be done in it, for a pointer and a finger, in the theme. It comes with two "
                "commands of its `id`, `library.<plugin>:<id>` and `reader.<plugin>:<id>`, with `key` as their key, which open "
                "the view and put it away again: in the help, keys.json and the shelf's and the page's ⋯. In it, Backspace "
                "goes back (`view.back`) and Escape closes it (`view.close`), and commands of `place: \"view\"` work while it "
                "has the keyboard. The view sees what a panel sees, and `import Omabook` gives it `InkSurface`, the pen's page "
                "(#78), and `PdfPage`, a page of a PDF (#304, the guide's \"A PDF's pages\"). InkSurface's `bounds()` says where each "
                "stroke is "
                "(`{id: rect}`, in item pixels; `boundsOf(id)` one), and its "
                "lasso's `selection` the strokes selected (`ids`, `box`, `strokes()` as `{id: base64}` for "
                "`omabook.recognize.ink`, `select(ids)`), so a plugin never reads the strokes' bytes itself; `hiddenStrokes` and "
                "`emphasizedStrokes` (ids) hide strokes or draw them in `emphasisColor` (#135), and each `inked` batch is one "
                "the change log takes. `DictationButton { target: editor; plugin: \"Notes\" }` (#148) is a microphone for a "
                "TextArea or TextField: held or pressed, or Ctrl+M in it, it puts what is said at its cursor, through speech to "
                "text as the person chose it (hosted only with `hosted: true`), shown while it listens, never with the AI Off. "
                "Omabook sets these on its root item, "
                "where it declares them: `beside` (true beside the page), `args` "
                "(what `ui.showView` was given; `{}` from a key). It calls `back()` on it, where there is one, before the view "
                "is closed: answering true means it went back within itself; and `takeFocus()` when the view gets the keyboard. "
                "The same `id` again replaces the view."},
               {"ui.showView", "ui.showView(id, args)", "",
                "Shows one of the plugin's views: beside the page while a book is open, in place of the shelf otherwise, as "
                "`ui.showGraph` does. `args` is any JSON, set as the view's `args`. From a launcher's `open`, a plugin's own "
                "item on the shelf opens in its view. Nothing happens where there is no window."},
               {"ui.closeView", "ui.closeView(id)", "", "Puts one of the plugin's views away, wherever it is shown."},
               {"ui.showGraph", "ui.showGraph({scope, book})", "",
                "Opens the knowledge graph in the window: of `book` (a number) when given, else of `scope` (a scope of "
                "`omabook.graph`, a world of the plugin's own say; `\"\"` is the library's). Beside the page while a book is "
                "open, in place of the shelf otherwise. Nothing happens where there is no window."},
               {"ui.set", "ui.set(key, value)", "", "Sets a value the plugin's panels and views are bound to, and that others can read."},
               {"ui.launcher", "ui.launcher({id, title, author, description, cover, open(context), removed(context)})", "",
                "Puts an entry on the shelf that is not a book: it is shown in every view of the library and found by a search "
                "like a book, and opening it (Space, Enter, a double click or a tap, as for any book) calls `open({launcher})` "
                "instead of the reader. `cover` is a picture in the plugin's folder; without one Omabook draws a cover from the "
                "theme, marked as something to start rather than to read. It is in the window only: not in the library, so "
                "never in the counts, the reading statistics, suggestions, the knowledge graph, tidying, sync, catalogs, the "
                "exports or the file manager, and it goes when the plugin is switched off or removed. When the reader takes it "
                "off the shelf (Remove), `removed({launcher})` is called and it stays off until the script puts it back; keep "
                "that choice in `settings` and offer the way back. The same `id` again replaces it; at most three a plugin."},
               {"ui.removeLauncher", "ui.removeLauncher(id)", "", "Takes one of the plugin's launchers off the shelf."},
               {"ui.notify", "ui.notify(text, {action, run})", "",
                "Says something briefly at the bottom of the window, as Omabook says what it just did: gone at a click or the "
                "next thing said. With `action` (the words of a button, such as `\"Open\"`) and `run`, a function, the button "
                "calls `run` once when pressed. Where there is no window (`omabook plugin run`) it is said as `say` says it."},
           }
           + askingEntries();
}

// The person's files and clipboard (#131), and what a plugin exports for them (#138).
QList<Entry> deskEntries() {
    return {
        {"ui.pickFile", "ui.pickFile({kinds, multiple, title})", "files",
         "Asks the person for a file with the desktop's own dialog (#131): `kinds` narrows it, `\"image\"`, `\"audio\"`, "
         "`\"video\"`, `\"text\"`, `\"pdf\"` or an extension such as `\".png\"` (any file when not given). A promise of "
         "the file, or of a list with `multiple: true`, or of `null` (an empty list) when they chose none or there is no "
         "window (a command). A file is `{name, size, type, width, height, bytes(), base64(), text(), copyTo(path)}`: "
         "`type` its MIME type, `width` and `height` a picture's; it is read only through these, never by its path, "
         "and `copyTo` writes it under the plugin's `data/` folder (answering its size). Only right after the person "
         "did something of the plugin's (ran one of its commands, used its view or panel): otherwise it throws."},
        {"ui.saveFile", "ui.saveFile({name, kinds, bytes, text})", "files",
         "Saves what the plugin made where the person chooses, with the desktop's own save dialog (#138): `name` is "
         "the file's name to start with (`\"Notebook.pdf\"`), in their Documents folder; `kinds` narrows the dialog as "
         "for `ui.pickFile`; `bytes` (an ArrayBuffer or a typed array, at most 64 MB) or `text` is what is written. "
         "Nothing of it is kept in the plugin's `data/` folder, so nothing of it goes to their other computers. A "
         "promise of `{name, size}` (the name they gave it, never the folder), of `null` when they chose none or "
         "there is no window (a command), or refused when it can't be written there. Only right after the person "
         "did something of the plugin's, as for `ui.pickFile`; otherwise it throws."},
        {"pdf.create", "pdf.create({width, height, title})", "",
         "A PDF to draw (#138), written by Omabook (Qt's own PDF writer): paths stay vectors, text is real text in an "
         "embedded font, pictures are decoded here. Sizes are in points (1/72 inch), from the top left of the page; "
         "`width` and `height` (595 by 842, A4, when not given) are each page's unless it says otherwise. It answers "
         "`{page({width, height}), pages(), bytes()}`: `page` adds a page and answers `{path(points, {width, color, "
         "alpha, fill, closed}), text(words, {x, y, size, font, color, alpha, bold, italic, width}), image(picture, "
         "{x, y, width, height})}`. A path's `points` are `[x, y, x, y, ...]`, `[[x, y], ...]` or `[{x, y}, ...]`, "
         "stroked `width` wide (1; 0 for none) with round ends and filled with `fill` when given; a colour is "
         "`\"#3366cc\"` or a name, `alpha` 0 to 1. Text has its top at `y`, is wrapped at `width` when given, and is in "
         "`font`: `\"\"` the app's, `\"reader\"` the reader's, `\"mono\"`, or a family by name. A picture is the bytes of "
         "a PNG, JPEG or WebP (or a picked file), drawn at its size in points unless `width` or `height` says (one "
         "keeps its shape). `bytes()` is the PDF as an ArrayBuffer, for `ui.saveFile` or `files.write`; it throws "
         "when a page has no size (1 to 14400 points a side) or a picture isn't one, over 2000 pages or 200000 "
         "items. No permission is needed: nothing is written until the plugin writes the bytes."},
        {"pdf.info", "pdf.info(file)", "files",
         "A promise of `{pages: [{width, height}, ...]}`: each page's size in points (1/72 inch), as it is shown. `file` "
         "is a PDF of the plugin's folder by its path (`\"data/pdfs/slides.pdf\"`) or a file the person picked "
         "(`ui.pickFile`). Read off the window's thread; refused when the file is no PDF or is locked with a password."},
        {"pdf.render", "pdf.render(file, page, {width})", "files",
         "A promise of page `page` (from 0) of a PDF, drawn off the window's thread, as the bytes of a PNG (an "
         "ArrayBuffer) `width` pixels wide, its height following the page's shape; twice the width in points when not "
         "given. At least 64 and at most 6000 pixels wide, and 32 million in all: past that it is drawn smaller. `file` "
         "as for `pdf.info`. To show a page in a view, use the QML item `PdfPage` instead."},
        {"pdf.copyBook", "pdf.copyBook(book, path)", "files",
         "Copies the PDF of library book `book` (its number) into the plugin's `data/` folder as `path` "
         "(`\"data/pdfs/slides.pdf\"`) and answers how many bytes. It throws when the book has no PDF, the PDF is over "
         "64 MB or the folder is full. The copy is the plugin's: it stays when the book changes or goes, and travels to "
         "the person's other computers with `data/`."},
        {"ui.clipboard.readText", "ui.clipboard.readText()", "clipboard",
         "The text on the clipboard, `\"\"` when there is none or no window. Like everything of `ui.clipboard`, only "
         "right after the person did something of the plugin's, as for `ui.pickFile`; otherwise it throws."},
        {"ui.clipboard.writeText", "ui.clipboard.writeText(text)", "clipboard",
         "Puts text on the clipboard; false where there is no window."},
        {"ui.clipboard.readImage", "ui.clipboard.readImage()", "clipboard",
         "The picture on the clipboard, as a PNG held as a picked file is (`{name, size, type, width, height, bytes(), "
         "base64(), copyTo(path)}`), or `null` when there is none."},
        {"ui.clipboard.writeImage", "ui.clipboard.writeImage(picture)", "clipboard",
         "Puts a picture on the clipboard: the bytes of a PNG or JPEG (an ArrayBuffer or a typed array), or a picture "
         "of the plugin's folder by its path. False where there is no window."},
    };
}

} // namespace ScriptApi
