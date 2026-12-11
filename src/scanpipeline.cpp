#include "scanpipeline.h"

#include <QHash>
#include <optional>
#include <utility>
#include <variant>

#include "library.h"
#include "papercopies.h"
#include "scandecision.h"
#include "scanstanding.h"
#include "spinebooks.h"

namespace {

using Scans::Finding;

// One reading, the photo it was seen in (by its place among the scan's), and
// what was found out about it: what the rules are told of it, and of a
// barcode what the catalogs and the library said of its ISBN.
struct Looked {
    qsizetype photo = 0;
    Scans::Reading reading;
    std::expected<ScanDecision::Known, Finding::Why> known;
    std::optional<std::expected<IsbnLookup::Found, Failure>> found;
};

// What the catalogs and the library said of each ISBN a scan read, each asked once.
using Asked = QHash<QString, std::expected<IsbnLookup::Found, Failure>>;

[[nodiscard]] std::expected<IsbnLookup::Found, Failure> lookedUp(const Library &library, const IsbnLookup::Catalogs &catalogs, Asked &asked,
                                                                 const QString &isbn) {
    if (const auto before = asked.constFind(isbn); before != asked.cend())
        return *before;
    return *asked.insert(isbn, IsbnLookup::find(library, isbn, catalogs));
}

// What the rules are told of what an ISBN was found to be. A lookup that found
// the book is sure of it; one that found none says whether nobody knows it or
// nobody could be asked.
[[nodiscard]] std::expected<ScanDecision::Known, Finding::Why> knownOf(const std::expected<IsbnLookup::Found, Failure> &found) {
    if (!found) {
        const bool asked = found.error().code() == Failure::Code::IsbnUnknown || found.error().code() == Failure::Code::NotAnIsbn;
        return std::unexpected(asked ? Finding::Why::Unknown : Finding::Why::NotLookedUp);
    }
    // Which book it is among those the library has not: by its title and
    // authors, as two computers tell a book without a file (Library::entryKeys).
    const BookMeta &meta = found->candidate.meta;
    return ScanDecision::Known{.book = found->mine.book,
                               .work = Library::entryKeys({}, {}, meta.title, meta.authors).value(0, found->isbn)};
}

// Finds out about one reading: a barcode's ISBN from the catalogs, a spine's
// title from the library alone (the reading is trusted, #385).
[[nodiscard]] Looked findOut(const Library &library, const IsbnLookup::Catalogs &catalogs, Asked &asked, qsizetype photo,
                             const Scans::Reading &reading) {
    if (const auto *const spine = std::get_if<Scans::SpineRead>(&reading.read))
        return {.photo = photo, .reading = reading, .known = SpineBooks::known(library, *spine), .found = std::nullopt};
    auto found = lookedUp(library, catalogs, asked, Scans::isbnOf(reading.read));
    return {.photo = photo, .reading = reading, .known = knownOf(found), .found = std::move(found)};
}

// The catalogs that could not answer, and why, each said once, in the order they were asked.
[[nodiscard]] QStringList problemsOf(const QList<Looked> &looked) {
    QStringList problems;
    for (const Looked &one : looked) {
        if (!one.found || !*one.found)
            continue;
        for (const QString &problem : (*one.found)->problems)
            if (!problems.contains(problem))
                problems << problem;
    }
    return problems;
}

// What a reading became, as its finding keeps it, and the finding that keeps it.
struct Became {
    Finding::State state = Finding::State::Waiting;
    qint64 copy = 0;
    Finding::Why why = Finding::Why::None;
    qint64 same = 0;
    qint64 book = 0; // the book its copy is of
    qint64 finding = 0;
    bool catalog = false; // a spine's new book was given a catalog's details
};

// Does what the rules said of one reading, seen in a photo of `spot`; `before`
// has what each reading before it became, and `problems` gains the catalogs
// that could not answer for a spine's new book.
struct Doing {
    Library &library;                     // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const Looked &looked;                 // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const QString &spot;                  // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const QList<Became> &before;          // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const IsbnLookup::Catalogs &catalogs; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    QStringList &problems;                // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context

    [[nodiscard]] std::expected<Became, Failure> operator()(const ScanDecision::Wait &wait) const {
        return Became{.state = Finding::State::Waiting, .why = wait.why};
    }
    [[nodiscard]] std::expected<Became, Failure> operator()(const ScanDecision::MovedOrSecond &asked) const {
        return Became{.state = Finding::State::Waiting, .copy = asked.copy, .why = Finding::Why::Moved};
    }
    [[nodiscard]] std::expected<Became, Failure> operator()(const ScanDecision::SameAs &same) const {
        return Became{.state = Finding::State::Same, .same = before.at(same.first).finding};
    }
    [[nodiscard]] std::expected<Became, Failure> operator()(const ScanDecision::ThisCopy &there) const {
        // A spine says nothing of the edition: the copy is only placed.
        const CopyDetails edition = looked.found && *looked.found ? IsbnLookup::editionOf(**looked.found) : CopyDetails{};
        return ScanStanding::stand(library, there, spot, edition).transform([](const PaperCopy &copy) {
            return Became{.state = Finding::State::Seen, .copy = copy.id, .book = copy.book};
        });
    }
    // Another copy of a book this scan made is a copy of that book.
    [[nodiscard]] std::expected<Became, Failure> operator()(const ScanDecision::CopyOfNewBook &another) const {
        return added(before.at(another.first).book);
    }
    [[nodiscard]] std::expected<Became, Failure> operator()(const ScanDecision::CopyOfBook &mine) const { return added(mine.book); }
    [[nodiscard]] std::expected<Became, Failure> operator()(const ScanDecision::NewBook & /*made*/) const { return added(0); }

private:
    // A paper copy of `book`, or of a new book with `book` 0. A barcode's is
    // added as a book added by its bare ISBN is, so the ISBN that was read is
    // the copy's own, with the edition's year and publisher (#395); a barcode
    // seen is a copy one has, also of an ISBN one has a copy with. A spine's
    // is of its book as read (SpineBooks).
    [[nodiscard]] std::expected<Became, Failure> added(qint64 book) const {
        if (const auto *const spine = std::get_if<Scans::SpineRead>(&looked.reading.read))
            return SpineBooks::add(library, *spine, book, spot, catalogs).transform([this](const SpineBooks::Made &made) {
                for (const QString &problem : made.problems)
                    if (!problems.contains(problem))
                        problems << problem;
                return Became{.state = Finding::State::Added, .copy = made.added.copy.id, .book = made.added.book, .catalog = made.catalog};
            });
        // The rules add only what a lookup was sure of; one that was not waits, as it would have.
        if (!looked.found || !*looked.found)
            return Became{.state = Finding::State::Waiting, .why = Finding::Why::NotLookedUp};
        IsbnLookup::Found found = **looked.found;
        if (book > 0)
            found.mine.book = book;
        return IsbnLookup::add(library, found, IsbnLookup::Again::Yes, spot).transform([](const IsbnLookup::Added &made) {
            return Became{.state = Finding::State::Added, .copy = made.copy.id, .book = made.book};
        });
    }
};

// What was read, as its finding keeps it: a spine's says whether its book was given a catalog's details.
[[nodiscard]] Scans::Read keptAs(const Scans::Read &read, const Became &became) {
    Scans::Read kept = read;
    if (auto *const spine = std::get_if<Scans::SpineRead>(&kept))
        spine->catalog = became.catalog;
    return kept;
}

// The copies of those numbers that are there.
[[nodiscard]] QList<PaperCopy> copiesOf(const Library &library, const QList<qint64> &numbers) {
    QList<PaperCopy> copies;
    for (const qint64 number : numbers)
        if (const auto copy = PaperCopies::copy(library, number))
            copies << *copy;
    return copies;
}

} // namespace

std::expected<ScanPipeline::Ran, Failure> ScanPipeline::run(Library &library, std::span<const ScanPhoto> photos,
                                                            const Scans::Reader &reader, const IsbnLookup::Catalogs &catalogs,
                                                            const QStringList &spots, const QList<qsizetype> &takes) {
    QList<Looked> looked;
    Asked asked;
    for (qsizetype photo = 0; photo < std::ssize(photos); ++photo) {
        const auto readings = reader(photos[photo]);
        if (!readings)
            return std::unexpected(readings.error());
        for (const Scans::Reading &reading : *readings)
            looked.append(findOut(library, catalogs, asked, photo, reading));
    }
    ScanDecision::Scene scene{.seen = {}, .spots = spots, .copies = ScanStanding::copies(library), .takes = takes};
    for (const Looked &one : std::as_const(looked))
        scene.seen << ScanDecision::Seen{.reading = one.reading, .looked = one.known, .photo = one.photo};
    const ScanDecision::Decided decided = ScanDecision::decide(scene);

    auto scan = Scans::start(library, photos, spots);
    if (!scan)
        return std::unexpected(scan.error());
    QStringList problems = problemsOf(looked);
    QList<Became> became;
    for (qsizetype place = 0; place < looked.size(); ++place) {
        const Looked &one = looked.at(place);
        auto done = std::visit(Doing{.library = library,
                                     .looked = one,
                                     .spot = spots.value(one.photo),
                                     .before = became,
                                     .catalogs = catalogs,
                                     .problems = problems},
                               decided.outcomes.at(place));
        if (!done)
            return std::unexpected(done.error());
        const auto finding = Scans::record(library, {.id = 0,
                                                     .scan = scan->id,
                                                     .photo = scan->photos.at(one.photo).id,
                                                     .area = one.reading.area,
                                                     .read = keptAs(one.reading.read, *done),
                                                     .state = done->state,
                                                     .copy = done->copy,
                                                     .why = done->why,
                                                     .same = done->same});
        if (!finding)
            return std::unexpected(finding.error());
        done->finding = finding->id;
        became << *done;
        scan->findings << *finding;
    }
    return Ran{.scan = std::move(*scan), .problems = problems, .notSeen = copiesOf(library, decided.notSeen)};
}
