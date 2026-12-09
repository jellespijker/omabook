#pragma once

#include <QJsonObject>
#include <QString>

#include "papercopies.h"
#include "scans.h"

class Library;

// A scan and its findings as the command line says them (#382, #398), to a
// person in lines and to an agent as JSON: the commands that start a scan and
// those that settle its findings say them the same way.
namespace ScanPrint {

// A finding as it is kept, and with it the book its copy is of, while the copy
// is there: "book" and "title"; and of one that waits as moved, also
// "spot_path", where that copy stands.
[[nodiscard]] QJsonObject findingJson(const Library &library, const Scans::Finding &finding);
// A scan as it is kept, each of its findings as findingJson() has it, the
// "books" that came from it: each a "book", its "title" and the "copies" the
// scan made of it that are still there; and the "shelves" seen in its photos,
// offered as spots (ScanShelves::Shelf::toJson).
[[nodiscard]] QJsonObject scanJson(const Library &library, const Scans::Scan &scan);

// How many of a scan's findings are in that state.
[[nodiscard]] qsizetype count(const Scans::Scan &scan, Scans::Finding::State state);
// "Scan 3: 2 photos, 5 added, 1 waiting, 0 dismissed", and how many were
// there already and seen in another photo too, when any were.
[[nodiscard]] QString summary(const Scans::Scan &scan);
// A finding in a line: its number, its state, what was read and what became of it, with tabs between.
[[nodiscard]] QString line(const Library &library, const Scans::Finding &finding);
// The scan: as JSON, or its summary and a line for each finding. A scan into
// a spot that was just made says too which copies standing there it did not
// see (`notSeen`, #399): in JSON "not_seen", each copy as CopyOps::described()
// has it, with its "title".
void say(const Library &library, const Scans::Scan &scan, bool json, const QList<PaperCopy> *notSeen = nullptr);

} // namespace ScanPrint
