#pragma once

#include <QStringList>
#include <expected>
#include <span>

#include "failure.h"
#include "isbnlookup.h"
#include "papercopies.h"
#include "scans.h"

class Library;

// A scan from its photos to the paper copies it makes (#382), the same
// whatever the photos came from and whoever reads them: the reader is handed
// in (BarcodeReader::read, or SpineReader's, #385; a scripted one in the
// tests), and so are the photos, each let in already (ScanPhoto). Every photo
// is read first; what was read is found out about, a barcode's ISBN from the
// catalogs (IsbnLookup) and a spine's title from the library alone
// (SpineBooks, which asks a catalog only to add to the new book it makes);
// the rules say what becomes of each
// reading (ScanDecision), told the spot each photo shows and the copies the
// library has (ScanStanding, #399); and only then is anything written: the
// scan with its photos, a paper copy for each reading the rules add,
// standing in its photo's spot, the copies a reading was brought up to what
// was seen of them, and a finding for every reading. It waits for its
// answers, so it is not for the window's thread.
namespace ScanPipeline {

struct Ran {
    Scans::Scan scan;     // as it is kept, with its photos and findings
    QStringList problems; // catalogs that could not answer, and why
    // The copies standing in a photo's spot that the scan did not see: left
    // where they are, since one lent out or behind another is not gone.
    QList<PaperCopy> notSeen;
};

// Each photo shows the spot at its place in `spots` (an id; empty, or none
// there, for none said), and is a frame of the take at its place in `takes`
// (frames of one video share a number other than 0, and overlap: #387).
// Refused, with nothing written, when the reader could not look at a photo.
[[nodiscard]] std::expected<Ran, Failure> run(Library &library, std::span<const ScanPhoto> photos, const Scans::Reader &reader,
                                              const IsbnLookup::Catalogs &catalogs = {}, const QStringList &spots = {},
                                              const QList<qsizetype> &takes = {});

} // namespace ScanPipeline
