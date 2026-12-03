#pragma once

#include <QList>
#include <QSize>
#include <QString>
#include <QtTypes>

class Library;

// Takes the scans and their findings (Scans) into the personal space's log
// (#401), each an entity of its own by a global id made up for it: "scan" and
// "finding". A number here is this computer's alone; the global id is what
// the person's other computers know it by.
//
// What a scan is, is said once: when it was started (`started`) and its
// photos (`photos`), each by the hash of what was kept, and its size: the
// photo's file travels beside the log (ScanPhotoSync), never in it. What a
// finding is, is said once too: its scan by that one's global id (`scan`), its
// photo by its place in the scan, counted from 1 (`photo`), where in it
// (`area`), and what was read (`kind`, `read`). What became of it is one field,
// the latest winning, so that what two computers settled is never mixed:
// `state`, {"state", "why", "copy"}, the paper copy by its global id.
//
// Nothing of them is ever in a shared or published space.
namespace ChangeLogScans {

inline constexpr auto scanEntity = "scan";
inline constexpr auto findingEntity = "finding";

// Every one the log knows nothing of yet: the baseline's, or on opening what
// was made before scans were in the log.
void syncToLog(const Library &library, bool baseline);
// The scans and findings a write touched, by their numbers.
void syncRowsToLog(const Library &library, const QList<qint64> &scans, const QList<qint64> &findings);

// A scan's photo as the log says it: the hash of the file, and its size.
struct Photo {
    QString hash;
    QSize size;
};
// The photos the log says a scan has, in their order, from its field `photos`.
[[nodiscard]] QList<Photo> photosOf(const QString &said);
// Those of the scan called so, as the log has them here.
[[nodiscard]] QList<Photo> photosOf(const Library &library, const QString &scan);

// What became of a finding, as its field `state` says it.
struct Settled {
    QString state;
    QString why;
    QString copy; // the paper copy's global id, when it made one
};
[[nodiscard]] Settled settledOf(const QString &said);

} // namespace ChangeLogScans
