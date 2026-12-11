#include "whatsnewplugins.h"

// The 0.8.0 release's entries: words a plugin marks in a book (#313), approval before a plugin gets what it
// asks for (#316), Barbarian Units among the plugins (#319), and reports on unless turned off (#326), which
// only a build with reports has to announce. And the 0.8.1 release's: approval for a plugin's own interface (#331).
// And the 0.9.0 release's: books brought up to date with newer AI features (#318), real events dated from Wikidata
// (#321), and how a book is written described as its graph is built (#342, #343). And the 0.9.1 release's: less
// memory held by a window left open (#349), and where MCP tools write (#346). And the 0.10.0 release's: observers of
// a hub (#335), and relation notes kept to the place they were said at (#347). And the 0.11.0 release's: less
// memory and a quicker start (#353). And the 0.12.0 release's: lending paper copies (#376), and a book's paper
// copies in its details (#395). And the 0.12.1 release's: bringing back what was read on an e-reader (#425), a hub
// set up from a linked computer (#329), and where each paper copy stands (#396), its spots put right and searched (#397).
// And the 0.13.0 release's: scans of shelves, by barcode and by spine, in the window (#400, #385). And the 0.13.1
// release's: forgetting chosen snapshots (#440), and reference works (#442, #451). And the 0.14.0 release's: a shelf
// scanned from a video (#387), with the computer's camera (#388) and from a phone through the hub (#390). And the 0.13.1
// release's: a reference work's pages chosen among, and shown, in the window (#451).
namespace {
QList<Manual::Step> paperBooksRelease();
} // namespace

QList<Manual::Step> pluginWordsRelease() {
    QList<Manual::Step> steps{
        {"plugin-words", "0.8.0", Manual::tr("Plugins can mark words"),
         Manual::tr("A plugin can mark words in the book you are reading and say something on them: point at a dotted line, or "
                    "tap it. {reader.plugin_marks} hides the marks or shows them; the book is not changed."),
         "", "reader.plugin_marks", "reader", ""},
        {"plugin-approval", "0.8.0", Manual::tr("Plugins wait for your approval"),
         Manual::tr("A plugin written into the plugin folder that asks for a permission, or for more than you approved, stays "
                    "off until you approve it in {library.plugins}. This guards against mistakes more than against intent."),
         "", "library.plugins", "library", ""},
        {"barbarian-units", "0.8.0", Manual::tr("Old measures, in metric"),
         Manual::tr("The Barbarian Units plugin marks old and imperial measures in the book you are reading and shows them in "
                    "metric: \"a hundred feet\" is about 30 metres. Install it from {library.plugins}."),
         "", "library.plugins", "library", ""},
#ifdef OMABOOK_REPORTS
        {"reports-counted", "0.8.0", Manual::tr("Reports are on unless turned off"),
         Manual::tr("A build that can send reports now has them on unless you turn them off, and counts each run: how long it "
                    "lasted, how it ended and a random install id. You are told first; {global.settings} and `omabook reports "
                    "off` turn them off."),
         "", "global.settings", "", ""},
#endif
        {"plugin-interface", "0.8.1", Manual::tr("Plugin panels need approval too"),
         Manual::tr("A new plugin with a panel or view of its own stays off until you approve its interface in "
                    "{library.plugins}: it can do all the window can. Plugins that already ran keep working."),
         "", "library.plugins", "library", ""},
        {"ai-update", "0.9.0", Manual::tr("Books that keep up with the AI"),
         Manual::tr("{library.ai_update} shows which books newer AI features could add to, says what it will send first, and keeps "
                    "what you changed by hand."),
         "", "library.ai_update", "library", ""},
        {"history-dates", "0.9.0", Manual::tr("Real events, dated"),
         Manual::tr("As a graph is built, a real event a book only names is dated from Wikidata, which is sent its name; "
                    "{library.chronology_book} shows it. This is on; switch it off in {global.settings}."),
         "", "library.chronology_book", "library", ""},
        {"graph-style", "0.9.0", Manual::tr("Tone and style with the graph"),
         Manual::tr("Building a graph now also describes how the chapters you read are written, in a few more AI requests. "
                    "{library.style_describe} does it for a book now; {global.settings} switches it off."),
         "", "library.style_describe", "library", ""},
        {"window-memory", "0.9.1", Manual::tr("A window left open stays smaller"),
         Manual::tr("A sync now needs far less memory, and what background work used is given back to the system when it "
                    "ends, where a window left open for hours could grow to several gigabytes."),
         "", "", "", ""},
        {"agent-writes", "0.9.1", Manual::tr("Agents write only new files"),
         Manual::tr("Over MCP, an agent writes only new files or into folders, in your home or temporary folder and never "
                    "hidden ones. For a mounted drive or an e-reader, use the command line."),
         "", "", "", ""},
        {"hub-observers", "0.10.0", Manual::tr("A hub can be watched"),
         Manual::tr("Give a home automation system a key of its own, and it reads one report of the hub's health and your"
                    " reading, and nothing else. `omabook hub observer add <key>` adds it; titles go only if you say so."),
         "", "", "", ""},
        {"note-places", "0.10.0", Manual::tr("Notes keep to your place"),
         Manual::tr("A relation shows only what you have read up to, other books' notes included. Some older notes stay "
                    "hidden until you have read far enough in the book that said them."),
         "", "", "", ""},
        {"smaller-quicker", "0.11.0", Manual::tr("A smaller, quicker Omabook"),
         Manual::tr("The window holds less memory and opens with less work, and a sync starts sooner. There is "
                    "nothing to set up."),
         "", "", "", ""},
    };
    steps += paperBooksRelease();
    return steps;
}

namespace {
// The paper books' entries, from lending in 0.12.0 to scanning a shelf in 0.13.0, and the reference works' pages in 0.13.1.
QList<Manual::Step> paperBooksRelease() {
    return {
        {"lending", "0.12.0", Manual::tr("Lend a paper book"),
         Manual::tr("{library.lend} notes who has a paper copy, since when and when it is due back, and {library.take_back} "
                    "that it came back. The shelf says what is out or overdue, and never who has it; is:lent finds it."),
         "lendButton|bookMore", "library.lend", "library", ""},
        {"paper-copies", "0.12.0", Manual::tr("Every paper copy of a book"),
         Manual::tr("A book's details list the paper copies you have of it, each with its edition, ISBN and a note of your "
                    "own. {library.copy_add} adds one, and the Paper mark on a cover says how many there are."),
         "detailsCopies", "library.copy_add", "library", ""},
        {"bring-back", "0.12.1", Manual::tr("Bring back what you read on an e-reader"),
         Manual::tr("With an e-reader mounted, Bring Back in {library.devices} brings its highlights, notes and bookmarks "
                    "into the library, from KOReader, a Kobo or a Kindle, with how far you read each book."),
         "", "library.devices", "library", ""},
        {"hub-setup", "0.12.1", Manual::tr("Set your hub up from here"),
         Manual::tr("{library.hubs} now sets up a hub's AI, libraries, background work and backups from this computer, with "
                    "no shell on the hub. Work that keeps failing stops, and the shelf says why and what to do."),
         "", "library.hubs", "library", ""},
        {"spots", "0.12.1", Manual::tr("Where each paper copy stands"),
         Manual::tr("Put a paper copy in a spot of your own, such as Study › Left cabinet: spots nest as deep as you like. "
                    "Choose or add one when you change a copy in a book's details, which then say where each copy stands; "
                    "rename, move or remove one there too. spot:Study in the search finds what is in Study and in every spot inside it."),
         "detailsCopies", "", "library", ""},
        {"shelf-scans", "0.13.0", Manual::tr("Scan a shelf into your paper books"),
         Manual::tr("Drop photos of books on the window: {library.scan} reads their barcodes, {library.scan_spines} the "
                    "titles on a shelf's spines. Each book found gets a paper copy where the photo was taken, and what a "
                    "scan could not settle waits in {library.scan_review}, beside its piece of the photo."),
         "", "library.scan", "library", ""},
        {"forget-snapshots", "0.13.1", Manual::tr("Forget the snapshots you choose"),
         Manual::tr("In {library.snapshots}, tick the snapshots you no longer want and see what would go here and at each "
                    "destination before you confirm; nothing brings a forgotten one back. Removing a destination asks "
                    "about what is kept there, and the snapshots of a library no longer in use are thinned each night "
                    "like any other's."),
         "", "library.snapshots", "library", ""},
        {"reference-works", "0.13.1", Manual::tr("Look the graph up in a reference work"),
         Manual::tr("A plugin can be a reference work, such as a fan wiki: as a book's graph is built, its people and "
                    "things are looked up there, and what a page says is told only once you have read up to the chapter "
                    "it cites. Where a name has several pages, {library.graph_book} shows them in the thing's details: "
                    "choose the one it is, or none."),
         "", "library.graph_book", "library", ""},
        {"reference-pages", "0.13.1", Manual::tr("Which page is it?"),
         Manual::tr("Where a reference work found several pages by a thing's name, its details in {library.graph} show them: "
                    "say which one it is, or none. What a page said of a thing, another name or a relation, says so there, "
                    "with the page to check."),
         "", "library.graph", "library", ""},
        {"shelf-video", "0.14.0", Manual::tr("Scan a whole cabinet from a video"),
         Manual::tr("Pan slowly along a cabinet with your phone or camera, then drop the video on the window or pick it "
                    "with {library.scan_spines}. Its spines are read in a few sharp frames, a book seen in several of "
                    "them is counted once, and only those frames are kept."),
         "", "library.scan_spines", "library", ""},
        {"camera-scan", "0.14.0", Manual::tr("Hold books up to the camera"),
         Manual::tr("{library.scan_camera} opens the computer's camera: hold books up one at a time with the barcode "
                    "toward it. Each is listed as it is read, once however long you hold it, and closing the camera scans "
                    "them all as one scan."),
         "", "library.scan_camera", "library", ""},
        {"phone-photos", "0.14.0", Manual::tr("Send shelf photos from your phone"),
         Manual::tr("A hub serves a page your phone's browser opens, no app needed: take photos there, each in the spot "
                    "you choose, and they are read as one scan that reaches your computers with their next sync. omabook "
                    "hub phone gives its address."),
         "", "library.hubs", "library", ""},
    };
}
} // namespace
