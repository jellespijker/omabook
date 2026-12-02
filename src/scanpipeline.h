#pragma once

#include <QStringList>
#include <expected>
#include <span>

#include "failure.h"
#include "isbnlookup.h"
#include "scans.h"

class Library;

// A scan from its photos to the paper copies it makes (#382), the same
// whatever the photos came from and whoever reads them: the reader is handed
// in (BarcodeReader::read; a scripted one in the tests), and so are the
// photos, each let in already (ScanPhoto). Every photo is read first; what
// was read is looked up (IsbnLookup); the rules say what becomes of each
// reading (ScanDecision); and only then is anything written: the scan with
// its photos, a paper copy for each reading the rules add, and a finding for
// every reading, added or waiting. It waits for its answers, so it is not for
// the window's thread.
namespace ScanPipeline {

struct Ran {
    Scans::Scan scan;     // as it is kept, with its photos and findings
    QStringList problems; // catalogs that could not answer, and why
};

// Refused, with nothing written, when the reader could not look at a photo.
[[nodiscard]] std::expected<Ran, Failure> run(Library &library, std::span<const ScanPhoto> photos, const Scans::Reader &reader,
                                              const IsbnLookup::Catalogs &catalogs = {});

} // namespace ScanPipeline
