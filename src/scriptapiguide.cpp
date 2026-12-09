// The parts of the plugin guide (scriptapi.cpp) on what a plugin makes and
// keeps: books of its own, and files, the person's among them (#131);
// and what it writes and records beside a book being read (#137, #135).

#include "scriptapi.h"

namespace ScriptApi {

QString referenceGuide() {
    return QStringLiteral(R"guide(
### A reference work

A plugin can be a **reference work** (#442): a work about the books it
covers, such as a fan wiki, which Omabook looks the graph's things up in.
It says so in plugin.json, and asks for no `http`: Omabook makes every
request itself, to the host named, with only a thing's name in it, or an
id the reference work's own answer held. The plugin only reads what came
back.

```json
"reference": {"title": "Coppermind", "host": "coppermind.net",
              "search": "/w/api.php?action=query&list=search&format=json&srsearch={name}",
              "page": "/w/api.php?action=parse&format=json&prop=wikitext&page={id}",
              "link": "/wiki/{id}",
              "covers": {"authors": ["Brandon Sanderson"], "series": [], "worlds": ["Cosmere"]}}
```

```js
// The ids of the pages that may go by the name, out of the search's answer.
function searched(name, answer) { return JSON.parse(answer).query.search.map(function (hit) { return hit.title; }); }
// A page: its title, the other names it goes by, and what it says, each
// claim with its citation as the reference work writes it.
function read(id, answer) {
    return {title: id, aliases: ["Wit"], claims: [
        {kind: "same", name: "Hoid", cite: {work: "The Way of Kings", chapter: "Chapter 3"}},
        {kind: "name", name: "Cephandrius", cite: {work: "Words of Radiance", chapter: "Interlude I-3"}},
        {kind: "date", when: {calendar: "gregorian", at: "1173"}, cite: {work: "Oathbringer", chapter: "Prologue"}},
        {kind: "order", order: "before", name: "The Everstorm", cite: {work: "Oathbringer", chapter: "Chapter 12"}}]};
}
```

Omabook keeps a claim at the end of the chapter it cites, in a book of the
library, and tells it only to a reader who got there; one without a
citation, citing a book the library lacks, or a chapter it can't surely
find, is left out. Two things a page says are the same are joined by
"same as", never merged. Only a page that goes by the thing's name exactly
(its title or another name) counts; among several, the person is asked.
A page that goes by the name as another name, not its title, is the
thing's only from the chapter a "name" or "same" claim of it cites for
that name: give that claim, or nothing of the page is kept, and no claim
of it is told before that chapter.
What is answered out of bounds (more than 10 ids, 40 names or 100 claims)
is refused.
)guide");
}

QString sectionsGuide() {
    return booksGuide() + filesGuide() + pdfGuide() + exportsGuide() + readerEventsGuide() + besideGuide() + marksGuide()
           + referenceGuide();
}

QString booksGuide() {
    return QStringLiteral(R"guide(
### A plugin that makes books

A plugin can write books of its own and go on writing them while they are
read: a story told chapter by chapter, a digest that grows every morning.
It needs the `files` permission, since a book it makes starts as a file it
wrote under its `data/` folder.

1. Write the book's file: `omabook.files.write("data/story.txt", text)`, in
   a format Omabook reads (plain text, Markdown, HTML) or one the plugin
   registers with `omabook.format.register`.
2. `const book = omabook.library.create({title, authors, tags, ...}, "data/story.txt")`
   copies it into the library and marks the book as the plugin's:
   `book.generated === omabook.plugin.id`. Keep `book.id`
   (`omabook.settings.set`), or find the plugin's books again with
   `omabook.library.list().filter((book) => book.generated === omabook.plugin.id)`.
3. To add to it, write the whole file again and call
   `omabook.library.replaceFile(book.id, "data/story.txt")`. If the reader
   has the book open it is read anew and they stay where they were, with
   the new chapters in the contents. Only a book the plugin made can be
   replaced or removed (`omabook.library.remove`); a book a person added,
   or another plugin's, throws.
4. Know where the reader is: `page.turned`, `book.opened` and `book.closed`
   all carry `{id, generated, private, section, sections, fraction, percent}`, and
   `omabook.reader.current()` answers the same, so
   `event.generated === omabook.plugin.id && event.section >= event.sections - 2`
   is "they are near the end of one of mine: write the next chapter".
5. Write with `omabook.ai.ask(prompt, {system, onText})`. The promise waits
   for the whole answer however long it takes; nothing times it out. Only
   the script's own code is timed (five seconds a call), so do the work in
   `.then`, not in a loop that waits.
6. Ask the reader where the story should go with
   `omabook.ui.ask({title: "What happens next?"})`, from a command with a
   key: a promise of their words, or `null` when they would rather not say.
   For more than one answer, `omabook.ui.form({title, fields: [...]})`
   puts a whole form: choices, numbers, switches, and fields shown only
   when another field says so. Of choices to tick several of, each may name a
   `group` to stand under.
7. Let a book be started from the shelf:
   `omabook.ui.launcher({id: "new", title: "Write a new story", open: start})`
   puts an entry among the books that calls `start` when it is opened,
   and is gone again when the plugin is switched off.
)guide");
}

// What the reader's events say, and when the open book's end is heard of (#334).
QString readerEventsGuide() {
    return QStringLiteral(R"guide(
### The reader's events

`book.opened`, `page.turned`, `book.closed` and `reader.selected` carry
`private`: true when the book is of a kind a plugin keeps private
(plugin.json's `"private"`), whether or not the person let it into a shared or
published space. A plugin that tells others what is read (a webhook, say)
checks it and says nothing of such a book. The other events about books
(`book.added`, `book.changed`, `book.removed`) and `library.list` don't carry it.

`book.closed` is sent when the reader goes back to the shelf, when another
book is opened over the open one (`book.closed` for that one first, then
`book.opened`), when the open book leaves the library, and when Omabook quits
with a book open, a stop signal (SIGTERM, SIGINT, SIGHUP: `pkill`, say)
included. On quitting, the window is gone at once and what the handler started
(a request, a program) has three seconds to finish. Suspending the computer
sends nothing, since the book stays open, and neither does a crash, a power cut
or Omabook being killed outright (SIGKILL, or the same stop signal twice):
don't count on a `book.closed` for every `book.opened`.
)guide");
}

QString filesGuide() {
    return QStringLiteral(R"guide(
### Files, pictures and the clipboard

With the `files` permission a plugin keeps what it makes under its `data/`
folder: text with `omabook.files.write`, and bytes, a picture or a sound, as
an ArrayBuffer or a typed array (`files.write` and `files.writeBytes`), or as
base64 (`files.writeBytes`). `files.readBytes` and `files.readBase64` read
them back, and a view shows one as
`"data:image/png;base64," + omabook.files.readBase64("data/one.png")`, or by
its path in the folder (`omabook.plugin.dataFolder`). A file holds at most
64 MB and the folder 1 GB (`files.usage()`); a path that leads out of the
folder throws.

```js
omabook.commands.register({id: "paste", title: "Paste a picture", place: "reader", key: "Ctrl+Shift+V", run: function () {
    const picture = omabook.ui.clipboard.readImage();    // the "clipboard" permission
    if (picture)
        picture.copyTo("data/pictures/" + Date.now() + ".png");
}});
omabook.commands.register({id: "add", title: "Add a picture", place: "reader", run: function () {
    return omabook.ui.pickFile({kinds: ["image"]}).then(function (file) {
        if (file)
            file.copyTo("data/pictures/" + file.name);
    });
}});
```

`omabook.ui.pickFile` asks the person with the desktop's own dialog, and
`omabook.ui.clipboard` reads and writes text and pictures; both only right
after the person did something of the plugin's (ran one of its commands,
used its view or panel), and otherwise throw. What they picked or copied is
read through what is answered (`bytes()`, `base64()`, `text()`,
`copyTo(path)`), never by its path. Where there is no window (a command)
nothing is picked and the clipboard is empty.

**Everything under `data/` goes to the person's other computers** when they
sync, as their books do: a file once, by its content, where the plugin is
installed too, and a file removed with `files.remove` is removed there.
`settings.json` stays on its computer, and so does a file over the limits.
None of it goes into a space shared with others.

To hand `omabook plugin run` more than a command line holds, give `-` for
the JSON and pipe it in: `omabook plugin run notes import - < pages.json`.
)guide");
}

// A PDF's pages as paper (#304).
QString pdfGuide() {
    return QStringLiteral(R"guide(
### A PDF's pages

With the `files` permission a plugin reads PDFs: ones under its folder, ones
the person picks, and a library book's, copied into `data/`.

```js
omabook.commands.register({id: "slides", title: "Write on a PDF", place: "view", run: function () {
    return omabook.ui.pickFile({kinds: [".pdf"]}).then(function (file) {
        if (!file)
            return;
        file.copyTo("data/pdfs/" + file.name);     // or omabook.pdf.copyBook(book.id, "data/pdfs/book.pdf")
        return omabook.pdf.info("data/pdfs/" + file.name).then(function (pdf) {
            omabook.ui.set("pdf", {file: "data/pdfs/" + file.name, pages: pdf.pages});
        });
    });
}});
```

In a view or panel, `import Omabook` gives the item `PdfPage`, which draws one
page off the window's thread, sharp at whatever size it is shown, a parent's
scale and the screen's included. It fills its rectangle, so give it the
page's shape, and lay an `InkSurface` over it to write on the page:

```qml
import QtQuick
import Omabook

PdfPage {
    id: paper
    file: "data/pdfs/slides.pdf"    // in this plugin's folder
    page: 0                         // from 0
    width: 600
    height: pageSize.width > 0 ? width * pageSize.height / pageSize.width : width
    InkSurface { anchors.fill: parent }
}
```

`status` is `PdfPage.Null`, `Loading`, `Ready` or `Error` (with `error`, why);
`pageCount` and `pageSize` (in points) are known once the file is open, and
`renderedWidth` is the picture's width in pixels. Make only the pages in sight
(a `ListView`): each holds its picture. A page is drawn again when `file` or
`page` changes; write a changed PDF under a new name. `omabook.pdf.render`
draws a page to a PNG for an export or a thumbnail.
)guide");
}

// What a plugin exports for the person, and asking the AI of private things (#138).
QString exportsGuide() {
    return QStringLiteral(R"guide(
### Exports: saving, PDFs and links

What a plugin exports for the person goes where they choose, not into
`data/` (which goes to their other computers): `omabook.ui.saveFile` asks
with the desktop's own save dialog, on their action as `pickFile` does, and
writes the bytes or text there. `omabook.pdf` draws a PDF to save, in the
app's fonts:

```js
omabook.commands.register({id: "export", title: "Export as PDF", place: "view", run: function () {
    const pdf = omabook.pdf.create({width: 595, height: 842, title: "Notebook"});
    const page = pdf.page();
    page.text("Monday", {x: 48, y: 40, size: 20, bold: true});
    page.path([48, 80, 200, 96, 320, 80], {width: 2, color: "#3366cc", alpha: 0.8});
    page.image(omabook.files.readBytes("data/pictures/one.png"), {x: 48, y: 120, width: 240});
    return omabook.ui.saveFile({name: "Notebook.pdf", kinds: [".pdf"], bytes: pdf.bytes()});
}});
```

A link to a place in a book opens Omabook there, from Markdown, a note or
a browser: `"omabook://book/" + book.global_id + "/section/" + section` (a
book's `global_id` from `library.get`, the same on each of the person's computers;
`section` from 0, or left out for where they left it). A window already
open takes it.

Before asking the AI about something private, `omabook.ai.status({hosted:
false})` says whether the model the person chose is their own (this
computer, their tailnet, an address they marked as theirs); `ai.ask(prompt,
{hosted: false})` then never sends it to anyone else's.
)guide");
}

QString besideGuide() {
    return QStringLiteral(R"guide(
### Writing beside a book, and recording beside it

A plugin that keeps notes beside what is read (a notebook) refers to the
book by a **passage**, as Omabook keeps a highlight: its words, a few just
before and after them, and where they are. The words find it again when the
book's file changes (a new edition, a typo fixed); the place finds it fast.

```js
const selected = omabook.reader.selection();          // {book, global_id, passage, confidence}, or null
const here = omabook.passages.make(book.id, {section: 3, fraction: 0.4});      // the words that start there
const chosen = omabook.passages.make(book.id, {section: 3, fraction: 0.4, quote: "the far pier"});
const again = omabook.passages.find(book.id, chosen);  // {passage, confidence} in the book as it is now, or null
omabook.on("reader.selected", function (event) { /* event.passage, null once nothing is selected */ });
```

A book's number (`id`) is this computer's; what a plugin keeps that travels
names a book by its `global_id`, which every book it is told of carries
(`library.list`, the events, `reader.current()`), the same on every computer,
and `omabook.library.byGlobalId(id)` finds it here. `library.sharedIn(id)`
says the shared and published spaces a book goes into: beside a book in one,
write as for others to read, and say nothing past where they read to.

On `InkSurface`, `hiddenStrokes` and `emphasizedStrokes` take stroke ids:
those strokes are not drawn, or drawn in `emphasisColor`, which is how a
page shows what was written at a moment of a recording. Only how they are
drawn changes. Each `inked` batch is one write of the change log
(`omabook.log.add`): a change too large for one (the lasso moving a whole
page) comes as several, those that add strokes before those that remove.

`omabook.ui.notify("Recording kept", {action: "Play", run: play})` says
something briefly at the bottom of the window, with a button.

A recording is large: `omabook.files.onDemand("data/recordings")` keeps the
recordings on the computer they were made on until another one opens them;
`omabook.files.status(path)` says whether one is here, and
`omabook.files.fetch(path)` brings it, a promise of its path:

```js
omabook.files.fetch(file).then(function () { return omabook.audio.play(file); });
```

Try recording without a window or a sound card in a **scratch library**, a
new folder that is none of your own libraries (`--create` makes it):
`omabook plugin run notes record --library /tmp/scratch --create --test-microphone tone --allow-microphone`.
The microphone hears a tone (or `silence`, or a WAV file of mono 16-bit
samples at 48 kHz) as fast as a real one would, what plays goes nowhere at
the speed it would play, and the yes to recording is given beforehand.
)guide");
}

} // namespace ScriptApi
