#include "scanpipeline.h"

#include <QHash>
#include <optional>
#include <utility>
#include <variant>

#include "library.h"
#include "papercopies.h"
#include "scandecision.h"

namespace {

using Scans::Finding;

// One reading, the photo it was seen in (by its place among the scan's), and
// what the catalogs and the library said of it.
struct Looked {
    qsizetype photo = 0;
    Scans::Reading reading;
    std::expected<IsbnLookup::Found, Failure> found;
};

// What the catalogs and the library said of each ISBN a scan read, each asked once.
using Asked = QHash<QString, std::expected<IsbnLookup::Found, Failure>>;

[[nodiscard]] std::expected<IsbnLookup::Found, Failure> lookedUp(const Library &library, const IsbnLookup::Catalogs &catalogs, Asked &asked,
                                                                 const Scans::Read &read) {
    const QString isbn = std::get<Scans::BarcodeRead>(read).isbn;
    if (const auto before = asked.constFind(isbn); before != asked.cend())
        return *before;
    return *asked.insert(isbn, IsbnLookup::find(library, isbn, catalogs));
}

// What the rules are told of a reading. A lookup that found the book is sure
// of it; one that found none says whether nobody knows it or nobody could be asked.
[[nodiscard]] ScanDecision::Seen seenAs(const Looked &looked) {
    if (!looked.found) {
        const bool asked =
            looked.found.error().code() == Failure::Code::IsbnUnknown || looked.found.error().code() == Failure::Code::NotAnIsbn;
        return {.reading = looked.reading, .looked = std::unexpected(asked ? Finding::Why::Unknown : Finding::Why::NotLookedUp)};
    }
    // Which book it is among those the library has not: by its title and
    // authors, as two computers tell a book without a file (Library::entryKeys).
    const BookMeta &meta = looked.found->candidate.meta;
    const QString work = Library::entryKeys({}, {}, meta.title, meta.authors).value(0, looked.found->isbn);
    return {.reading = looked.reading, .looked = ScanDecision::Known{.book = looked.found->mine.book, .work = work}};
}

// The catalogs that could not answer, and why, each said once, in the order they were asked.
[[nodiscard]] QStringList problemsOf(const QList<Looked> &looked) {
    QStringList problems;
    for (const Looked &one : looked) {
        if (!one.found)
            continue;
        for (const QString &problem : one.found->problems)
            if (!problems.contains(problem))
                problems << problem;
    }
    return problems;
}

// Does what the rules said of one reading: the paper copy it makes, none when
// it waits. `books` has, for each reading before it, the book that one gave a
// copy of.
[[nodiscard]] std::expected<std::optional<PaperCopy>, Failure> done(Library &library, const ScanDecision::Outcome &outcome,
                                                                    const Looked &looked, const QList<qint64> &books) {
    if (std::holds_alternative<ScanDecision::Wait>(outcome))
        return std::nullopt;
    // A copy of the library's book, or a new book with one: as a book added by its bare ISBN, so the ISBN that
    // was read is the copy's own, with the edition's year and publisher (#395). Another copy of a book this
    // scan made is a copy of that book. A barcode seen is a copy one has, also of an ISBN one has a copy with.
    IsbnLookup::Found found = *looked.found;
    if (const auto *const another = std::get_if<ScanDecision::CopyOfNewBook>(&outcome))
        found.mine.book = books.at(another->first);
    return IsbnLookup::add(library, found, IsbnLookup::Again::Yes).transform([](const IsbnLookup::Added &made) {
        return std::optional(made.copy);
    });
}

} // namespace

std::expected<ScanPipeline::Ran, Failure> ScanPipeline::run(Library &library, std::span<const ScanPhoto> photos,
                                                            const Scans::Reader &reader, const IsbnLookup::Catalogs &catalogs) {
    QList<Looked> looked;
    Asked asked;
    for (qsizetype photo = 0; photo < std::ssize(photos); ++photo) {
        const auto readings = reader(photos[photo]);
        if (!readings)
            return std::unexpected(readings.error());
        for (const Scans::Reading &reading : *readings)
            looked.append({.photo = photo, .reading = reading, .found = lookedUp(library, catalogs, asked, reading.read)});
    }
    QList<ScanDecision::Seen> seen;
    for (const Looked &one : std::as_const(looked))
        seen << seenAs(one);
    const ScanDecision::Decided decided = ScanDecision::decide(seen);

    auto scan = Scans::start(library, photos);
    if (!scan)
        return std::unexpected(scan.error());
    QList<qint64> books;
    for (qsizetype place = 0; place < looked.size(); ++place) {
        const ScanDecision::Outcome &outcome = decided.outcomes.at(place);
        const auto copy = done(library, outcome, looked.at(place), books);
        if (!copy)
            return std::unexpected(copy.error());
        books << (*copy ? (*copy)->book : 0);
        const auto *const waits = std::get_if<ScanDecision::Wait>(&outcome);
        const auto finding = Scans::record(library, {.id = 0,
                                                     .scan = scan->id,
                                                     .photo = scan->photos.at(looked.at(place).photo).id,
                                                     .area = looked.at(place).reading.area,
                                                     .read = looked.at(place).reading.read,
                                                     .state = *copy ? Finding::State::Added : Finding::State::Waiting,
                                                     .copy = *copy ? (*copy)->id : 0,
                                                     .why = waits ? waits->why : Finding::Why::None});
        if (!finding)
            return std::unexpected(finding.error());
        scan->findings << *finding;
    }
    return Ran{.scan = std::move(*scan), .problems = problemsOf(looked)};
}
