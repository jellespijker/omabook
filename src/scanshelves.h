#pragma once

#include <QJsonObject>
#include <QList>
#include <QRectF>
#include <QString>
#include <expected>

#include "failure.h"
#include "scans.h"
#include "spots.h"

class Library;

// The shelves a scan saw in its photos, offered as spots and never made
// unasked (#385): a half-seen shelf at a photo's edge would make a wrong one.
// A shelf is a row of the spines read in one photo, told apart from the row
// above and below by where the spines stand; they are numbered from the top.
// The person makes one a spot, and the copies its spines made or saw then
// stand there.
namespace ScanShelves {

// A shelf seen in one photo of a scan.
struct Shelf {
    qint64 photo = 0;       // the scan's photo it was seen in
    int number = 0;         // from the top of the photo, counted from 1
    QRectF area;            // where in the photo, as a finding's area is measured (Scans::Reading::area)
    QList<qint64> findings; // the spines seen on it, from the left

    // {"photo", "shelf", "region": {"x", "y", "width", "height"}, "findings"}.
    [[nodiscard]] QJsonObject toJson() const;
};

// The shelves in each of a scan's photos that spines were read in, photo by
// photo and each from the top.
[[nodiscard]] QList<Shelf> of(const Scans::Scan &scan);

// Makes the shelf a finding was seen on a spot: `name` inside the spot its
// photo shows (at the top for a photo of none), or the spot of that name
// there already; and every paper copy the findings on that shelf made or saw
// that is still there stands in it. Refused for a number that is no
// finding's (NoSuchFinding), and as adding a spot is (SpotNeedsName,
// SpotNameIsPath). Answers the spot.
[[nodiscard]] std::expected<Spot, Failure> make(const Library &library, qint64 finding, const QString &name);

} // namespace ScanShelves
