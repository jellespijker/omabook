#include "manual.h"

// The help's page on the chronology (helptopics.cpp holds the others).

Manual::Topic Manual::chronologyTopic() {
    return {"chronology",
            Manual::tr("The chronology"),
            Manual::tr("When the events of your books happen in their stories."),
            {
                {Manual::tr("Story time"),
                 Manual::tr("The chronology puts the events you read in the order they happen in their world, not the "
                            "order you read them in: a flashback lands where it belongs. {library.chronology_book} shows "
                            "the selected book's, {reader.chronology} the open book's, and {graph.chronology} that of what "
                            "the graph shows. It is not When it was revealed in the graph, which is the order you learned "
                            "things in.")},
                {Manual::tr("Never ahead of you"),
                 Manual::tr("Every time and every order is kept with the place in the book where it was told, so the "
                            "chronology holds only what you have read, also on a timeline your book shares with another.")},
                {Manual::tr("Timelines"),
                 Manual::tr("Each lane is a timeline: a book's own, a series', a world's or real history, under the ruler "
                            "of its calendar. Lanes that line up share one axis. A real date puts an event on real history, "
                            "which is how books with nothing else in common meet.")},
                {Manual::tr("Timelines that branch"),
                 Manual::tr("A timeline can branch off another at an event: the same up to it, its own after it, as "
                            "alternate history is of real history. Its lane begins where it splits off, beside the one it "
                            "branches off, and shares what came before. When the AI reads one, it only proposes it: take "
                            "it or not over the lanes. By hand, `omabook chronology timeline branch <name> --from "
                            "<timeline> --at <event>`.")},
                {Manual::tr("Where the times come from"),
                 Manual::tr("As the AI builds a book's graph, it notes when events happen, as far as the book says, and "
                            "what comes before what; it never guesses a date. {library.ai_update} does it for a book built "
                            "before. By hand, `omabook chronology set-when`, `order`, `place` and "
                            "`timeline add`, which win over what the books say.")},
                {Manual::tr("Real events"),
                 Manual::tr("An event of real history that a book only names is dated from Wikidata as its graph is built, once you "
                            "have read that far. Only its name is sent, and the card marks the date as looked up, with its page there. "
                            "Where more than one event goes by the name and the text doesn't tell which, the card asks you, and "
                            "nothing is placed. A book's own date comes first, and yours before both. Switch it off in the settings "
                            "({global.settings}) or with `omabook chronology lookup off`.")},
                {Manual::tr("Unplaced, and contradictions"),
                 Manual::tr("{chronology.unplaced} shows the events no time or order is known of. An event in a "
                            "contradiction is ringed, and its card says what was said where and which was followed.")},
                {Manual::tr("The card"),
                 Manual::tr("A click or a tap on an event shows what is known of it. {chronology.page} goes back to the "
                            "page it was revealed on, and {chronology.graph} shows it in the graph.")},
                {Manual::tr("Filters and moving around"),
                 Manual::tr("{chronology.filter} filters by timeline, book, series, collection, character, place, group or "
                            "theme; {chronology.range} keeps a stretch of time, and {chronology.filter_clear} takes them "
                            "off. {chronology.zoom_in} and {chronology.zoom_out} zoom, {chronology.fit} fits it all; the "
                            "wheel, a drag and a pinch do the same.")},
                {Manual::tr("From a terminal"),
                 Manual::tr("`omabook chronology <book>` prints it, `--format csv`, `graphml` or `dot` writes it for other "
                            "tools, and the MCP tool `chronology` gives it to an agent.")},
            }};
}
