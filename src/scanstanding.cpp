#include "scanstanding.h"

#include <algorithm>
#include <optional>

#include "copyops.h"
#include "spots.h"

QList<ScanDecision::Standing> ScanStanding::copies(const Library &library) {
    const SpotTree spots(library);
    QList<ScanDecision::Standing> standing;
    for (const PaperCopy &copy : PaperCopies::all(library))
        standing << ScanDecision::Standing{
            .copy = copy.id, .book = copy.book, .isbn = copy.details.isbn, .spot = spots.standing(copy.details.spot)};
    return standing;
}

QString ScanStanding::spotOf(const Library &library, const Scans::Finding &finding) {
    const auto scan = Scans::scan(library, finding.scan);
    if (!scan)
        return {};
    const auto photo = std::ranges::find(scan->photos, finding.photo, &Scans::Photo::id);
    return photo == scan->photos.cend() ? QString() : photo->spot;
}

std::expected<PaperCopy, Failure> ScanStanding::stand(const Library &library, const ScanDecision::ThisCopy &copy, const QString &spot,
                                                      const CopyDetails &edition) {
    const auto was = PaperCopies::copy(library, copy.copy);
    if (!was)
        return std::unexpected(Failure(Failure::Code::NoSuchCopy, {QString::number(copy.copy)}));
    CopyOps::Said said;
    // What the person said of the copy stays: the edition read only fills what was left unsaid.
    if (copy.completes) {
        said.isbn = edition.isbn;
        if (was->details.year == 0 && edition.year > 0)
            said.year = edition.year;
        if (was->details.publisher.isEmpty() && !edition.publisher.isEmpty())
            said.publisher = edition.publisher;
    }
    if (copy.places)
        said.spot = spot;
    if (said == CopyOps::Said{})
        return *was;
    return CopyOps::change(library, copy.copy, said);
}
