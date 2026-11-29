// What a plugin writes beside a book being read (#137), as its script sees
// it, built by ScriptReading (scriptreading.cpp) from its native side, which
// is an argument here and never reachable from the script: `omabook.reader`
// with its selection, `omabook.passages`, `omabook.marks` (#313), and of `omabook.library`
// `byGlobalId`, `sharedIn`, and a book's and an author's style (#176). scriptapireading.cpp describes it.
(function (native) {
    "use strict";

    function aBook(book) {
        var id = Number(book && typeof book === "object" ? book.id : book);
        if (!(id > 0))
            throw new TypeError("A book is named by its number (book.id), such as 12.");
        return id;
    }

    function aSection(section) {
        if (!(typeof section === "number" && section >= 0 && section <= 2147483647 && Math.floor(section) === section))
            throw new RangeError("A section is a whole number from 0, not \"" + section + "\".");
        return section;
    }

    // Given the plugin's host, for where the reader is, and the prelude's parse.
    return function (host, parse) { return {
        reader: {
            current: function () { return parse(host.reading()); },
            open: function (id, place) {
                var at = place && place.section !== undefined;
                host.openBook(Number(id) || 0, at ? Number(place.section) || 0 : -1, at ? Number(place.fraction) || 0 : 0);
            },
            reload: function () { host.reloadBook(); },
            selection: function () { return parse(native.selection()); }
        },
        marks: Object.freeze({
            set: function (book, section, marks) {
                if (!Array.isArray(marks))
                    throw new TypeError("marks.set takes a list of marks: [{text, tooltip, before, after}].");
                return native.setMarks(aBook(book), aSection(section), JSON.stringify(marks));
            },
            list: function (book, section) { return parse(native.listMarks(aBook(book), aSection(section))); },
            clear: function (book) { native.clearMarks(book === undefined || book === null ? 0 : aBook(book)); }
        }),
        passages: Object.freeze({
            make: function (book, place) {
                if (place === null || typeof place !== "object")
                    throw new TypeError("A passage is made at a place, {section, fraction} with the words chosen there (quote) "
                                        + "or not, or of a selection, as reader.selection() answers it.");
                return parse(native.make(aBook(book), JSON.stringify(place)));
            },
            find: function (book, passage) {
                if (passage === null || typeof passage !== "object" || typeof passage.from !== "object")
                    throw new TypeError("find takes a passage as passages.make answers it: {from, to, quote, before, after}.");
                return parse(native.find(aBook(book), JSON.stringify(passage)));
            }
        }),
        library: {
            byGlobalId: function (id) { return parse(native.byGlobalId(String(id || ""))); },
            sharedIn: function (book) { return parse(native.sharedIn(aBook(book))); },
            style: function (book) { return parse(native.style(aBook(book))); },
            authorStyle: function (author, options) {
                if (typeof author !== "string" || author.trim() === "")
                    throw new TypeError("authorStyle takes an author's name, as the books have it (book.authors).");
                return parse(native.authorStyle(author, String((options || {}).tenant || "")));
            }
        }
    }; };
})
