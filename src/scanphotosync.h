#pragma once

#include <QJsonObject>

#include "library.h"
#include "remote.h"
#include "sync.h"

// The photos of the scans between one's own computers (#401): files of the
// personal space, as a book's are, never in the change log. The log says of
// each scan its photos, each by the hash of its file (ChangeLogScans), so a
// computer that took a scan from the log knows which files it lacks. Once the
// log went, each side is asked what it holds and what it lacks of them, by the
// scan's global id and the photo's place in it; each file one side lacks and
// the other holds goes there once, and is taken only when it holds what the
// log says it does. An Omabook that has no scans in its log answers nothing,
// and nothing goes. Never in a dry run.
//
// A hub answers the same (#416, HubSyncSteps): it keeps the photos of the
// scans its library took from the log, as any computer does, so that one that
// syncs only through it gets them; and only to one's own computers.
namespace ScanPhotoSync {

// This computer's side, `omabook sync --scan-photos`: {"held": {"<scan>/<n>":
// "<the file>"}, "lacking": ["<scan>/<n>", ...]}.
[[nodiscard]] QJsonObject survey(const Library &library);
// `omabook sync --take-scan-photos <request>`: takes each file the request
// names ({"files": [{"photo": "<scan>/<n>", "file"}]}) as that photo, when it
// is one this computer lacks and the file holds what the log says it does:
// {"taken"}.
[[nodiscard]] QJsonObject take(const Library &library, const QJsonObject &request);

// Here, once the log went: fetches what this side lacks and sends what there lacks, counted in `summary`.
void exchange(const Library &library, const Remote &remote, SyncSummary &summary);

} // namespace ScanPhotoSync
