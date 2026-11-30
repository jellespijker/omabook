#pragma once

#include <QHash>
#include <QSet>
#include <QString>
#include <span>

#include "library.h"
#include "spacereducer.h"
#include "spacereplay.h"
#include "strayidentifiers.h"

// What a take (synctake.h) asks of the change log, folded as the log is read,
// so that it is never held all at once: a large log takes some hundreds of MB
// then, and what is folded of it far less (#349). Which ids are one book or
// one thing, and which links are trusted, is read first, from the part of the
// log that says so. Each side's computer is asked about its books alone, so
// only they are folded for it.
struct SyncTakeLog {
    QHash<QString, QString> canonical;  // the ids the books' same-as links stand for
    ReducedState mine;                  // the books as this computer's own operations leave them
    ReducedState theirs;                // the same of the other computer's
    ReducedState theirsByName;          // theirs, each book by the id its own operations name, links not followed
    ReducedState merged;                // both sides' operations, as the log's rules merge them
    QSet<QString> weak;                 // the books paired on less than their global id (BookLinks::weaklyPaired)
    StrayIdentifiers stray;             // the identifiers books have of one kept apart
    QHash<QString, QString> sameThings; // the ids the graph's same-as links stand for
    QSet<QString> theirThings;          // the things the other computer's operations are of, by the ids they stand for
    QHash<QString, QString> thingNames; // the name each thing of the graph was given, by its own id

    // Of the log of `library`, and of `incoming` after it, which it doesn't
    // hold (a dry run's), for a take here from the computer `peer`; never a
    // link not of one book (BookLinks::trusted). A dry run leaves the graph
    // be, so none of it is folded then.
    [[nodiscard]] static SyncTakeLog of(const Library &library, std::span<const SpaceOperation> incoming, const QString &peer, bool dryRun);
};
