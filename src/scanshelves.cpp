#include "scanshelves.h"

#include <QJsonArray>
#include <algorithm>
#include <optional>
#include <variant>

#include "copyops.h"
#include "library.h"
#include "papercopies.h"

using namespace Qt::StringLiterals;

namespace {

using Scans::Finding;

// The shelves the findings of one photo stand on, from the top: a finding
// whose middle is within the height of the shelf above it is on that shelf,
// since the spines on one shelf stand side by side.
[[nodiscard]] QList<ScanShelves::Shelf> shelvesIn(qint64 photo, QList<Finding> findings) {
    std::ranges::sort(findings, {}, [](const Finding &finding) { return finding.area.center().y(); });
    QList<ScanShelves::Shelf> shelves;
    for (const Finding &finding : findings) {
        const double middle = finding.area.center().y();
        if (shelves.isEmpty() || middle > shelves.last().area.bottom())
            shelves << ScanShelves::Shelf{
                .photo = photo, .number = static_cast<int>(shelves.size()) + 1, .area = finding.area, .findings = {}};
        shelves.last().area = shelves.last().area.united(finding.area);
        shelves.last().findings << finding.id;
    }
    for (ScanShelves::Shelf &shelf : shelves) {
        // From the left, as they stand.
        std::ranges::sort(shelf.findings, {},
                          [&findings](qint64 id) { return std::ranges::find(findings, id, &Finding::id)->area.left(); });
    }
    return shelves;
}

// The findings of a scan seen in one of its photos.
[[nodiscard]] QList<Finding> findingsIn(const Scans::Scan &scan, qint64 photo) {
    QList<Finding> in;
    for (const Finding &finding : scan.findings)
        if (finding.photo == photo)
            in << finding;
    return in;
}

// The spot `path` names inside `parent`, by its names, when it is there.
[[nodiscard]] std::optional<Spot> there(const SpotTree &tree, QString parent, const QString &path) {
    std::optional<Spot> found;
    for (const QString &name : Spots::parts(path)) {
        const QList<Spot> in = tree.in(parent);
        const auto named =
            std::ranges::find_if(in, [&name](const Spot &spot) { return spot.name.compare(name, Qt::CaseInsensitive) == 0; });
        if (named == in.end())
            return std::nullopt;
        found = *named;
        parent = named->id;
    }
    return found;
}

} // namespace

QJsonObject ScanShelves::Shelf::toJson() const {
    QJsonArray seen;
    for (const qint64 finding : findings)
        seen << finding;
    return {{"photo", photo},
            {"shelf", number},
            {"region", QJsonObject{{"x", area.x()}, {"y", area.y()}, {"width", area.width()}, {"height", area.height()}}},
            {"findings", seen}};
}

QList<ScanShelves::Shelf> ScanShelves::of(const Scans::Scan &scan) {
    QList<Shelf> shelves;
    for (const Scans::Photo &photo : scan.photos) {
        const QList<Finding> in = findingsIn(scan, photo.id);
        if (std::ranges::any_of(in, [](const Finding &finding) { return std::holds_alternative<Scans::SpineRead>(finding.read); }))
            shelves << shelvesIn(photo.id, in);
    }
    return shelves;
}

std::expected<Spot, Failure> ScanShelves::make(const Library &library, qint64 finding, const QString &name) {
    const auto seen = Scans::finding(library, finding);
    const auto scan = seen ? Scans::scan(library, seen->scan) : std::nullopt;
    if (!scan)
        return std::unexpected(Failure(Failure::Code::NoSuchFinding, {QString::number(finding)}));
    const auto photo = std::ranges::find(scan->photos, seen->photo, &Scans::Photo::id);
    const QString in = photo == scan->photos.end() ? QString() : photo->spot;
    const QList<Shelf> shelves = shelvesIn(seen->photo, findingsIn(*scan, seen->photo));
    const auto shelf = std::ranges::find_if(shelves, [finding](const Shelf &one) { return one.findings.contains(finding); });
    if (shelf == shelves.end())
        return std::unexpected(Failure(Failure::Code::NoSuchFinding, {QString::number(finding)}));
    auto spot = Spots::add(library, name, in);
    if (!spot && spot.error().code() == Failure::Code::SpotThere)
        if (const auto made = there(SpotTree(library), in, name))
            spot = *made;
    if (!spot)
        return spot;
    for (const qint64 one : shelf->findings) {
        const auto kept = Scans::finding(library, one);
        const bool hasCopy = kept && (kept->state == Finding::State::Added || kept->state == Finding::State::Seen);
        if (!hasCopy || !PaperCopies::copy(library, kept->copy))
            continue;
        const auto placed =
            CopyOps::change(library, kept->copy, {.isbn = {}, .edition = {}, .publisher = {}, .note = {}, .year = {}, .spot = spot->id});
        if (!placed)
            return std::unexpected(placed.error());
    }
    return spot;
}
