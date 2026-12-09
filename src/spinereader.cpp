#include "spinereader.h"

#include <QBuffer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <utility>

#include "airegistry.h"
#include "scanphoto.h"

using namespace Qt::StringLiterals;

namespace {

// The longest side of the photo the model is shown to find its shelves: enough to see the rows of books by.
constexpr int overviewSide = 1600;

// The picture as it is sent: a JPEG file's bytes.
[[nodiscard]] Seeing::Picture pictureOf(const QImage &image) {
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "JPG", 90);
    return {.bytes = bytes, .mimeType = u"image/jpeg"_s};
}

// The JSON object in a model's answer, which may come between words or in a block of code.
[[nodiscard]] std::optional<QJsonObject> objectIn(const QString &answer) {
    const qsizetype from = answer.indexOf(u'{');
    const qsizetype to = answer.lastIndexOf(u'}');
    if (from < 0 || to < from)
        return std::nullopt;
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(answer.mid(from, to - from + 1).toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return std::nullopt;
    return document.object();
}

// A place in a picture as a model says it, as a part of its width or height:
// some say it from 0 to 1, as asked, and some from 0 to 1000.
[[nodiscard]] double partOf(const QJsonValue &value) {
    const double said = value.toDouble();
    return std::clamp(said > 1.0 ? said / 1000.0 : said, 0.0, 1.0);
}

// Where in a tile a spine is, as its "box" says: [left, top, right, bottom].
[[nodiscard]] std::optional<QRectF> boxOf(const QJsonValue &value) {
    const QJsonArray box = value.toArray();
    if (box.size() != 4)
        return std::nullopt;
    const QRectF area = QRectF(QPointF(partOf(box.at(0)), partOf(box.at(1))), QPointF(partOf(box.at(2)), partOf(box.at(3)))).normalized();
    return area.isEmpty() ? std::nullopt : std::optional(area);
}

// What a tile's answer says, placed in the photo.
[[nodiscard]] QList<SpineTiles::Seen> seenIn(const QString &answer, qsizetype tile, const QRect &where) {
    const auto spines = SpineReader::spinesOf(answer);
    if (!spines)
        return {{.tile = tile, .area = QRectF(where), .read = {}, .unplaced = false, .tileUnread = true}};
    QList<SpineTiles::Seen> seen;
    for (const SpineReader::Spine &spine : *spines) {
        QRectF area(where);
        if (spine.box)
            area = QRectF(where.x() + spine.box->x() * where.width(), where.y() + spine.box->y() * where.height(),
                          spine.box->width() * where.width(), spine.box->height() * where.height());
        seen << SpineTiles::Seen{.tile = tile, .area = area, .read = spine.read, .unplaced = !spine.box, .tileUnread = false};
    }
    return seen;
}

} // namespace

QString SpineReader::shelvesPrompt() {
    return u"This is a photo of books standing on shelves. Say where each shelf of books is, from the top down: the top and the "
           "bottom of the row of books standing on it, as parts of the picture's height from 0 (its top) to 1 (its bottom). "
           "Answer with JSON alone, in this form: {\"shelves\": [{\"top\": 0.1, \"bottom\": 0.4}]}"_s;
}

QString SpineReader::spinesPrompt() {
    return u"This is part of a photo of books standing on a shelf. For every spine in it, write down only what you can actually "
           "read on that spine: do not guess, and do not complete anything from memory. Give the title and the author exactly as "
           "printed. Give an empty title for a spine you cannot read, and an empty author when none is printed or you cannot read "
           "it. Set \"partly\" to true when you could read only part of the title: hidden, worn, or cut off at the edge of the "
           "picture. Give where the spine is as \"box\": [left, top, right, bottom], as parts of the picture's width and height "
           "from 0 to 1. Answer with JSON alone, in this form: "
           "{\"spines\": [{\"title\": \"\", \"author\": \"\", \"partly\": false, \"box\": [0, 0, 0, 0]}]}"_s;
}

QList<SpineTiles::Shelf> SpineReader::shelvesOf(const QString &answer) {
    const auto said = objectIn(answer);
    if (!said)
        return {};
    QList<SpineTiles::Shelf> shelves;
    for (const auto &value : said->value("shelves"_L1).toArray()) {
        const QJsonObject shelf = value.toObject();
        const double top = partOf(shelf.value("top"_L1));
        const double bottom = partOf(shelf.value("bottom"_L1));
        if (bottom > top)
            shelves << SpineTiles::Shelf{.top = top, .bottom = bottom};
    }
    std::ranges::sort(shelves, {}, &SpineTiles::Shelf::top);
    return shelves;
}

std::optional<QList<SpineReader::Spine>> SpineReader::spinesOf(const QString &answer) {
    const auto said = objectIn(answer);
    if (!said || !said->value("spines"_L1).isArray())
        return std::nullopt;
    QList<Spine> spines;
    for (const auto &value : said->value("spines"_L1).toArray()) {
        const QJsonObject spine = value.toObject();
        spines << Spine{.read = {.title = spine.value("title"_L1).toString().simplified(),
                                 .author = spine.value("author"_L1).toString().simplified(),
                                 .partly = spine.value("partly"_L1).toBool(),
                                 .catalog = false},
                        .box = boxOf(spine.value("box"_L1))};
    }
    return spines;
}

std::expected<QList<Scans::Reading>, Failure> SpineReader::read(const ScanPhoto &photo, const Model &model) {
    const QImage &picture = photo.picture();
    const QImage overview = std::max(picture.width(), picture.height()) > overviewSide
                                ? picture.scaled(overviewSide, overviewSide, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                                : picture;
    const auto shelvesSaid = model(pictureOf(overview), shelvesPrompt());
    if (!shelvesSaid)
        return std::unexpected(shelvesSaid.error());
    const QList<QRect> tiles = SpineTiles::tiles(picture.size(), shelvesOf(*shelvesSaid));
    QList<SpineTiles::Seen> seen;
    for (qsizetype tile = 0; tile < tiles.size(); ++tile) {
        const auto said = model(pictureOf(picture.copy(tiles.at(tile))), spinesPrompt());
        if (!said)
            return std::unexpected(said.error());
        seen << seenIn(*said, tile, tiles.at(tile));
    }
    // Across and down alike in the photo's width (Scans::Reading::area).
    const double width = picture.width();
    QList<Scans::Reading> readings;
    for (const SpineTiles::Seen &spine : SpineTiles::reconciled(tiles, seen))
        readings << Scans::Reading{
            .area = QRectF(spine.area.x() / width, spine.area.y() / width, spine.area.width() / width, spine.area.height() / width),
            .read = spine.read};
    return readings;
}

Scans::Reader SpineReader::with(const Settings &settings) {
    return [&settings](const ScanPhoto &photo) {
        return read(photo, [&settings](const Seeing::Picture &picture, const QString &prompt) {
            return AiRegistry::see(settings, picture, prompt);
        });
    };
}
