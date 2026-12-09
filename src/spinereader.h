#pragma once

#include <QList>
#include <QRectF>
#include <QString>
#include <expected>
#include <functional>
#include <optional>

#include "failure.h"
#include "scans.h"
#include "seeing.h"
#include "spinetiles.h"

class Settings;

// The reader of spines (#385): one of the readers a scan can be handed
// (Scans::Reader). It shows a photo of a shelf to a model that sees pictures
// (Seeing, ADR 0008) and answers with a reading for every spine, with the
// title and the author as the model read them. It does not say which book a
// spine is: the scan does that (ScanPipeline, SpineBooks).
//
// The model is first asked where the shelves are, in the photo made smaller,
// and then shown each shelf in tiles of about a quarter of it, at the
// photo's own resolution (SpineTiles); a spine seen in two tiles is one
// reading. It is asked for only what it can read, exactly as printed, with an
// empty title or author where it can't, and to say when it read only part of
// a title: that is what was found on the spike (#370), and nothing it says is
// completed from memory. A tile whose answer can't be understood is one
// reading of no title, over the whole tile, so that it waits for the person
// with its piece of the photo rather than be passed over.
namespace SpineReader {

// A model that sees: the picture and what is asked of it, answered in words.
using Model = std::function<std::expected<QString, Failure>(const Seeing::Picture &picture, const QString &prompt)>;

// What the model is asked of the whole photo, and of each tile.
[[nodiscard]] QString shelvesPrompt();
[[nodiscard]] QString spinesPrompt();

// The shelves a model's answer to shelvesPrompt() says, from the top down;
// none when it can't be understood.
[[nodiscard]] QList<SpineTiles::Shelf> shelvesOf(const QString &answer);
// A spine as a model's answer to spinesPrompt() says it: where in the tile,
// in its width and height (0 to 1), when it said so.
struct Spine {
    Scans::SpineRead read;
    std::optional<QRectF> box;
};
// The spines it says; nothing when the answer can't be understood.
[[nodiscard]] std::optional<QList<Spine>> spinesOf(const QString &answer);

// Reads the spines in a photo with `model`. Fails as the model fails, with
// nothing read: a scan then writes nothing.
[[nodiscard]] std::expected<QList<Scans::Reading>, Failure> read(const ScanPhoto &photo, const Model &model);

// The reader a scan is handed: read() with the provider chosen for seeing
// pictures (AiRegistry::see), which refuses with why where there is none,
// where hosted is not allowed for it, and with the AI Off. `settings` must
// outlive it.
[[nodiscard]] Scans::Reader with(const Settings &settings);

} // namespace SpineReader
