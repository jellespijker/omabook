#pragma once

#include "library.h"
#include "spacereducer.h"

// What each side of a sync between two Omabooks that speak the change log
// takes in of the scans and their findings (#401, ChangeLogScans), once both
// hold the same operations: a scan this side lacks is made here, with a row
// for each of its photos, whose file comes beside the log (ScanPhotoSync); a
// finding is made here, or becomes what the log says became of it. A
// finding's paper copy is said by its global id and kept here by its number
// here: one not here yet (its book waits) is none until a sync that brings it.
// Taken after the paper copies, so a finding finds the copy it made.
namespace SyncTakeScans {

// Never on a dry run: a scan changes nothing a dry run lists.
void take(const Library &library, const ReducedState &merged);

} // namespace SyncTakeScans
