#pragma once

#include <QJsonObject>
#include <QString>

#include "scans.h"

class Library;

// A scan and its findings as the command line says them (#382, #398), to a
// person in lines and to an agent as JSON: the commands that start a scan and
// those that settle its findings say them the same way.
namespace ScanPrint {

// A finding as it is kept, and with it the book its copy is of, while the copy is there: "book" and "title".
[[nodiscard]] QJsonObject findingJson(const Library &library, const Scans::Finding &finding);
// A scan as it is kept, each of its findings as findingJson() has it, and the
// "books" that came from it: each a "book", its "title" and the "copies" the scan made of it that are still there.
[[nodiscard]] QJsonObject scanJson(const Library &library, const Scans::Scan &scan);

// How many of a scan's findings are in that state.
[[nodiscard]] qsizetype count(const Scans::Scan &scan, Scans::Finding::State state);
// "Scan 3: 2 photos, 5 added, 1 waiting, 0 dismissed".
[[nodiscard]] QString summary(const Scans::Scan &scan);
// A finding in a line: its number, its state, what was read and what became of it, with tabs between.
[[nodiscard]] QString line(const Library &library, const Scans::Finding &finding);
// The scan: as JSON, or its summary and a line for each finding.
void say(const Library &library, const Scans::Scan &scan, bool json);

} // namespace ScanPrint
