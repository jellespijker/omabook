// The part of the plugin API table (scriptapi.cpp) for what a plugin writes
// beside a book being read (#137): the reader's selection, passages of a
// book, the words it marks in one (#313), and books by the id that is the
// same on every computer.
// scriptreading.js builds them.

#include "scriptapi.h"

namespace ScriptApi {

QList<Entry> readingEntries() {
    return {
        {"reader.selection", "reader.selection()", "",
         "The words selected in the reader, as a passage of the open book: `{book, global_id, passage, confidence}`, "
         "or `null` when none are. `passage` is what `passages.make` answers, its words placed in the book's own text "
         "nearest where the reader is; `confidence` (0 to 1) is how sure that is. The event `reader.selected` says "
         "when it changes."},
        {"passages.make", "passages.make(book, place)", "",
         "A passage of a book, to refer to and find again later (as Omabook keeps a highlight's): `{from: {section, "
         "fraction}, to, quote, before, after}`, its words (`quote`) with a few just before and after them, and where "
         "they are. `place` is `{section, fraction}`: the words that start there, twelve of them; with `quote`, those "
         "words where they are nearest the place (it throws when they aren't in the book); or a passage, or a "
         "selection as `reader.selection()` answers it. A page without words (a comic's) is its place alone."},
        {"passages.find", "passages.find(book, passage)", "",
         "A passage found again in the book's text as it is now: `{passage, confidence}`, or `null` when too little "
         "of it is there. By its words first, those around them and its place telling one occurrence from another, "
         "nearest its own section; then by most of its words, when a few changed (a new edition, a typo fixed). "
         "`confidence` is 1 when all its words and those around them are there, less as fewer are."},
        {"marks.set", "marks.set(book, section, marks)", "",
         "Marks words in a section of a book (a section as `library.text` counts them) with a short text of the "
         "plugin's own, in place of the marks it had there; `[]` takes them away. A mark is `{text, tooltip, before, "
         "after}`: `text` the words as `library.text` gives them, `tooltip` the plain text shown on them, and `before` "
         "and `after`, which may be left out, the words just before and after that pick where they are meant; without "
         "them every place the words are is marked. The book is not changed. Answers how many were kept: not those "
         "without words or tooltip, of more than 500 characters of words, said twice, or past 2,000 a section; a "
         "tooltip is cut to 500 characters. A PDF and a comic are not marked (0). See \"Marking words in a book\"."},
        {"marks.list", "marks.list(book, section)", "",
         "This plugin's marks of a section: `[{text, tooltip, before, after, places}]`, `places` how many places in "
         "the section's text each is found in (0 when the words aren't there)."},
        {"marks.clear", "marks.clear(book)", "", "Takes away this plugin's marks of a book, and with no book given, of every book."},
        {"library.byGlobalId", "library.byGlobalId(id)", "",
         "The book of a global id, as `library.get` answers it without `files`, or `null` when this library has none. "
         "Every book a plugin is told of (`library.list`, `get`, `search`, the events, `reader.current()`) carries "
         "`global_id`, which is the same on every computer the book is on, where its number (`id`) differs: keep that "
         "to name a book in what travels."},
        {"library.sharedIn", "library.sharedIn(id)", "",
         "The spaces a book goes into beyond the person's own computers: `[{space, kind, name, collection}]`, a shared "
         "space (`kind` `\"shared\"`) or a published one (`\"published\"`) whose collection holds it; `[]` when it "
         "stays the person's own. A book of a kind a plugin keeps private is in none unless the person let it go. "
         "What a plugin writes beside a book in one is for others to read: say nothing past where they read to."},
        {"library.style", "library.style(id)", "",
         "How a book is written, as far as the person has read it and no further (`begun` false, and nothing else "
         "told, for a book not begun): `{book, begun, whole, measured, language, sections, measures, described}`. "
         "`measures` is counted from its words on this computer, with no AI: `{words, sentences, sentence_length: "
         "{mean, median, p90, histogram: [{from, to, count}]}, paragraph_length: {mean, histogram}, dialogue_share, "
         "scene_share, point_of_view, tense, vocabulary: {variety}, reading_level: {lix, band}, chapter_words}`, "
         "shares from 0 to 1, `point_of_view` `first`, `second`, `third-close` or `third-distant`, `tense` `past`, "
         "`present` or `mixed`; what couldn't be told is left out (point of view, tense and reading level outside "
         "English, Dutch, German, French and Spanish, paragraphs in a PDF). `described` is there once the person had "
         "the AI describe it: `{tone, voice, tropes, pace, turns: [{section, turn}], chapters: [{section, tension, "
         "pace, turn, tone, voice, tropes}]}`, `tension` from 0 to 10, every other value a word of a closed list: "
         "`pace` slow, steady, brisk, breathless; `turn` inciting, complication, midpoint, reversal, climax, "
         "resolution; `tone` warm, bleak, playful, ominous, melancholy, hopeful, tense, comic, solemn, wistful, "
         "matter-of-fact, dreamlike; `voice` plain, lyrical, wry, formal, colloquial, ornate, terse, analytical; "
         "`tropes` quest, coming-of-age, found-family, reluctant-hero, mentor, rivals, slow-romance, "
         "enemies-to-allies, revenge, investigation, heist, ticking-clock, secret-identity, betrayal, redemption, "
         "journey-home, stranger, unreliable-narrator, frame-story, flashbacks, survival, intrigue. So a profile "
         "holds no name, phrase or event of the book, and can be put in a prompt as technique to write with; what a "
         "model then writes from it is still the plugin's to check, against the book's names (`graph.ofBook(id)`, "
         "their `name` and `data.aliases`) and its words (`library.text`). A book not measured yet is measured as "
         "it is asked for, which takes a moment for a long one."},
        {"library.authorStyle", "library.authorStyle(author, {tenant})", "",
         "An author's style: their books' profiles put together, each as far as it was read: `{author, measures, "
         "described: {tone, voice, tropes, pace}, books: [as library.style answers]}`. Of the books of one top-level "
         "collection (the graph's tenants): `tenant` names it (a collection's name, `\"unfiled\"`), else the one with "
         "the most books. `language`, with the point of view, tense and reading level, is there only when the books "
         "measured share one."},
    };
}

QString marksGuide() {
    return QStringLiteral(R"guide(
### Marking words in a book

A plugin can mark words of a book in the reader and say something short on
them, without changing the book or writing to the knowledge graph: what a
hundred feet is in metres, what an old word means. No permission is needed.

```js
omabook.on("page.turned", function (at) {
    const text = omabook.library.text(at.id, at.section);
    const found = text.match(/\d[\d.,]*\s+feet\b/g) || [];
    omabook.marks.set(at.id, at.section, found.map(function (words) {
        const metres = Math.round(parseFloat(words.replace(/,/g, "")) * 0.3048);
        return {text: words, tooltip: "about " + metres + " metres"};
    }));
});
```

- The words are matched as the page shows them: soft hyphens don't count, any
  run of white space (a no-break space, the end of a line) is one space, and
  capitals count. They are found whole: "5 feet" is not in "25 feet" or in
  "5.5 feet".
- Without `before` and `after` every place the words are is marked. With them,
  only the places whose neighbouring words they are: compared as words, so
  punctuation between doesn't matter, but each must be a whole word
  (`{text: "a hundred feet", before: "fell", after: "to the river"}`).
- `marks.set` replaces what the plugin had in that section, so setting it
  again on every visit is fine. `marks.list` says in how many places each was
  found, which `omabook plugin run` shows without a window.
- On the page a mark is a dotted line under the words. Pointing at it, tapping
  it, or selecting the words with the keyboard shows the tooltip as plain text
  with the plugin's name, below what the graph knows of the same words.
  The reader can hide all plugins' marks (the command `reader.plugin_marks`).
- Marks are kept on this computer alone, for this plugin: they are not synced,
  not shared and never sent to a model. A plugin that is switched off shows
  none; one that is removed loses them. PDFs and comics are not marked.
- At most 500 characters of tooltip and 2,000 marks a section.
)guide");
}

} // namespace ScriptApi
