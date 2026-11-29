#include "whatsnewfixes.h"

// What the releases that are mostly fixes brought. Out of whatsnew.cpp, which says how an entry is written.

namespace {

// The 0.5.3 release's entries: nothing deleted where there is no trash (#285), a tidy that keeps what only the
// folded copy had (#282), a sync that keeps typed details and books added again (#284, #290), a hub that takes
// its owner's computers after pairing (#283), and snapshots opened with their recovery key (#292).
QList<Manual::Step> safetyRelease() {
    return {
        {"trash-or-nothing", "0.5.3", Manual::tr("Nothing deleted without a trash"),
         Manual::tr("On a disk or share where no trash folder can be made, Omabook no longer deletes files while saying "
                    "they went to the trash. It says why, and leaves everything where it was."),
         "", "", "", ""},
        {"tidy-kept", "0.5.3", Manual::tr("A tidy keeps every detail"),
         Manual::tr("When {library.tidy} folds two copies of a book, what only one had, such as its description or tags, "
                    "moves to the one kept. Where the two differ, it names what would be lost and leaves the pair "
                    "unticked."),
         "", "library.tidy", "library", ""},
        {"sync-kept", "0.5.3", Manual::tr("A sync keeps your changes"),
         Manual::tr("Adding a file on another computer no longer replaces details you changed, and a book you removed and "
                    "added again syncs again. Update your computers and your hubs."),
         "", "library.sync", "library", ""},
        {"hub-owner", "0.5.3", Manual::tr("Your hub knows your computers"),
         Manual::tr("A hub no longer refuses your computer as someone else's after a pairing. Update the hub and your "
                    "computers, then run `omabook hub status <hub>` once on a computer still linked, before linking "
                    "others."),
         "", "library.hubs", "library", ""},
        {"recovery-open", "0.5.3", Manual::tr("Snapshots open on a new computer"),
         Manual::tr("The recovery key now opens snapshots on a second disk or elsewhere from a new computer, in "
                    "{library.snapshots}. Nothing that was there then is thinned from that computer."),
         "", "library.snapshots", "library", ""},
    };
}

// The 0.5.4 release's entries: no library made where --library names none (#248), a search that needs no accents
// and knows a language by either code (#236, #237), editors that say what changed elsewhere (#249), a
// collection's own names carried by a sync (#305), and a hub that comes back after an update (#307, #252).
QList<Manual::Step> findingRelease() {
    return {
        {"library-asked", "0.5.4", Manual::tr("A mistyped folder makes no library"),
         Manual::tr("`--library` no longer makes a new, empty library where there is none: add `--create` to start one, in a "
                    "sync to a new folder too. Update your computers and your hubs together."),
         "", "", "", ""},
        {"accents", "0.5.4", Manual::tr("Search without the accents"),
         Manual::tr("Typing uber now finds Über. A language is found under either of its codes: lang:en and lang:eng "
                    "find the same books."),
         "search|searchChoice", "library.search", "library", ""},
        {"changed-meanwhile", "0.5.4", Manual::tr("No change saved over unseen"),
         Manual::tr("A collection, a thing in the graph or a margin note that was changed meanwhile is now said before you "
                    "save over it, with the other change there to take."),
         "", "", "", ""},
        {"collection-names", "0.5.4", Manual::tr("Your names sync with their collection"),
         Manual::tr("A thing you renamed in one collection's knowledge graph is called so on your other computers after a "
                    "sync, in that collection alone."),
         "", "library.graph", "library", ""},
        {"hub-returns", "0.5.4", Manual::tr("A hub that comes back"),
         Manual::tr("The hub's container no longer restarts again and again after an update. Linking to a hub with Tailscale "
                    "SSH on now says why it can't work, and what to do."),
         "", "library.hubs", "library", ""},
    };
}

} // namespace

QList<Manual::Step> fixReleases() { return safetyRelease() + findingRelease(); }

// The 0.7.1 release's entry: check boxes whose captions wrap (#310).
QList<Manual::Step> laterFixReleases() {
    return {
        {"captions-wrap", "0.7.1", Manual::tr("Settings that fit a narrow window"),
         Manual::tr("In a narrow window, the long captions of the check boxes in the settings ({global.settings}) now take "
                    "a second line instead of being cut off."),
         "", "global.settings", "", ""},
    };
}
