#include "spinetiles.h"

#include <QSet>
#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

#include "curation.h"

namespace {

// Tiles across one shelf: a quarter of a shelf each read 98% of the titles
// that could be read, a whole shelf 85% (#370).
constexpr int across = 4;
// How much neighbouring tiles share, in the photo's width: wider than any
// spine, so every spine is whole in one of them.
constexpr double sharedPart = 1.0 / 14;
// How much more than a shelf a tile shows above and below it, in the photo's
// height: a model says where a shelf is roughly.
constexpr double margin = 0.03;
// How much of the smaller of two readings' places must be the other's for them to be one spine.
constexpr double sameWhere = 0.5;

// Where `count` pieces of `piece` start along `length`, evenly, the first at
// 0 and the last ending at its end.
[[nodiscard]] QList<int> starts(int length, int piece, int count) {
    QList<int> at;
    for (int place = 0; place < count; ++place)
        at << (count == 1 ? 0 : static_cast<int>(std::lround(static_cast<double>(length - piece) * place / (count - 1))));
    return at;
}

// The band of a photo `height` tall that a shelf is, with its margin.
[[nodiscard]] std::pair<int, int> bandOf(const SpineTiles::Shelf &shelf, int height) {
    const double top = std::clamp(std::min(shelf.top, shelf.bottom) - margin, 0.0, 1.0);
    const double bottom = std::clamp(std::max(shelf.top, shelf.bottom) + margin, 0.0, 1.0);
    const int from = static_cast<int>(std::floor(top * height));
    return {from, std::max(1, static_cast<int>(std::ceil(bottom * height)) - from)};
}

// How good a reading is: a whole title over part of one, a title over none, an author over none, more of a title over less.
[[nodiscard]] std::tuple<bool, bool, bool, qsizetype> worth(const Scans::SpineRead &read) {
    return {!read.title.trimmed().isEmpty() && !read.partly, !read.title.trimmed().isEmpty(), !read.author.trimmed().isEmpty(),
            read.title.trimmed().size()};
}

// Whether two readings in overlapping tiles are of one spine.
[[nodiscard]] bool oneSpine(const QRectF &shared, const SpineTiles::Seen &earlier, const SpineTiles::Seen &later) {
    if (earlier.tileUnread || later.tileUnread || earlier.tile == later.tile)
        return false;
    const QString key = Curation::titleKey(earlier.read.title);
    const bool sameTitle = !key.isEmpty() && !earlier.read.partly && !later.read.partly && key == Curation::titleKey(later.read.title);
    if (earlier.unplaced || later.unplaced)
        return sameTitle;
    if (!shared.contains(earlier.area.center()) || !shared.contains(later.area.center()))
        return false;
    const QRectF both = earlier.area.intersected(later.area);
    const double smaller = std::min(earlier.area.width() * earlier.area.height(), later.area.width() * later.area.height());
    return sameTitle || (smaller > 0 && both.width() * both.height() >= sameWhere * smaller);
}

} // namespace

QList<QRect> SpineTiles::tiles(QSize size, const QList<Shelf> &shelves) {
    if (size.isEmpty())
        return {};
    const int shared = static_cast<int>(std::lround(size.width() * sharedPart));
    const int wide = std::min(size.width(), (size.width() + (across - 1) * shared) / across);
    QList<std::pair<int, int>> bands;
    for (const Shelf &shelf : shelves)
        bands << bandOf(shelf, size.height());
    if (bands.isEmpty()) {
        // Rows about as tall as a tile is wide, sharing as much as tiles side by side do.
        const int tall = std::min(size.height(), wide);
        const int rows =
            tall >= size.height() ? 1 : static_cast<int>(std::ceil(static_cast<double>(size.height() - shared) / (tall - shared)));
        for (const int top : starts(size.height(), tall, rows))
            bands << std::pair{top, tall};
    }
    QList<QRect> cut;
    for (const auto &[top, tall] : std::as_const(bands))
        for (const int left : starts(size.width(), wide, wide >= size.width() ? 1 : across))
            cut << QRect(left, top, wide, tall);
    return cut;
}

QList<SpineTiles::Seen> SpineTiles::reconciled(const QList<QRect> &tiles, const QList<Seen> &seen) {
    QList<Seen> kept;
    QSet<qsizetype> taken; // the places in `kept` another reading was found to be: each is one spine at most
    for (const Seen &one : seen) {
        qsizetype same = -1;
        for (qsizetype place = 0; place < kept.size() && same < 0; ++place) {
            const Seen &before = kept.at(place);
            if (taken.contains(place) || before.tile < 0 || before.tile >= tiles.size() || one.tile < 0 || one.tile >= tiles.size())
                continue;
            if (oneSpine(QRectF(tiles.at(before.tile).intersected(tiles.at(one.tile))), before, one))
                same = place;
        }
        if (same < 0) {
            kept << one;
            continue;
        }
        taken.insert(same);
        if (worth(one.read) > worth(kept.at(same).read))
            kept[same] = one;
    }
    return kept;
}
