#pragma once

#include <QList>
#include <QRect>
#include <QRectF>
#include <QSize>

#include "scans.h"

// How a photo of a shelf is cut up for a model to read its spines (#385).
// Shown whole, a photo loses a third of its titles: a model is shown it at a
// size it can take, and the print on a spine is then too small (#370). So
// each shelf is cut into tiles of about a quarter of its width, at the
// photo's own resolution, each overlapping the next so that every spine is
// whole in at least one; and a spine seen in two tiles is then one spine.
namespace SpineTiles {

// A shelf of books seen in a photo: from the top of its row of books to the
// bottom, in the photo's height (0 at the top, 1 at the bottom).
struct Shelf {
    double top = 0;
    double bottom = 1;

    bool operator==(const Shelf &) const = default;
};

// The tiles a photo of `size` is cut into, in its pixels, shelf by shelf
// from the top and each shelf from the left: four across a shelf, as tall as
// it is with a margin, overlapping their neighbours by about a fourteenth of
// the photo's width. With no shelves said, rows as tall as a tile is wide,
// overlapping alike.
[[nodiscard]] QList<QRect> tiles(QSize size, const QList<Shelf> &shelves);

// A spine as it was read in a tile, placed in the photo.
struct Seen {
    qsizetype tile = 0; // the tile it was read in, by its place among tiles()
    QRectF area;        // where in the photo, in its pixels
    Scans::SpineRead read;
    // Where in the tile it is was not said: `area` is the whole tile, and it
    // is the same spine as another only by its title.
    bool unplaced = false;
    // Nothing in the tile could be understood: `area` is the whole tile, and
    // it is no other spine.
    bool tileUnread = false;

    bool operator==(const Seen &) const = default;
};

// One of each spine: two readings in overlapping tiles, both in the part the
// tiles share, are one spine when they are of the same title or where they
// were seen overlaps by half; the better of the two is kept (a whole title
// over part of one, a title over none, an author over none). Each reading is
// one spine at most, so two of the same book side by side stay two. In the
// order they were seen.
[[nodiscard]] QList<Seen> reconciled(const QList<QRect> &tiles, const QList<Seen> &seen);

} // namespace SpineTiles
