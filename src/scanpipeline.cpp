#include "scanpipeline.h"

#include <QHash>
#include <utility>
#include <variant>

#include "library.h"
#include "papercopies.h"
#include "scandecision.h"
#include "scanstanding.h"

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
        return {.reading = looked.reading,
                .looked = std::unexpected(asked ? Finding::Why::Unknown : Finding::Why::NotLookedUp),
                .photo = looked.photo};
    }
    // Which book it is among those the library has not: by its title and
    // authors, as two computers tell a book without a file (Library::entryKeys).
    const BookMeta &meta = looked.found->candidate.meta;
    const QString work = Library::entryKeys({}, {}, meta.title, meta.authors).value(0, looked.found->isbn);
    return {.reading = looked.reading, .looked = ScanDecision::Known{.book = looked.found->mine.book, .work = work}, .photo = looked.photo};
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

// What a reading became, as its finding keeps it, and the finding that keeps it.
struct Became {
    Finding::State state = Finding::State::Waiting;
    qint64 copy = 0;
    Finding::Why why = Finding::Why::None;
    qint64 same = 0;
    qint64 book = 0; // the book its copy is of
    qint64 finding = 0;
};

// Does what the rules said of one reading, seen in a photo of `spot`; `before`
// has what each reading before it became.
struct Doing {
    Library &library;            // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const Looked &looked;        // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const QString &spot;         // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const QList<Became> &before; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context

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
        return ScanStanding::stand(library, there, spot, IsbnLookup::editionOf(*looked.found)).transform([](const PaperCopy &copy) {
            return Became{.state = Finding::State::Seen, .copy = copy.id, .book = copy.book};
        });
    }
    // A copy of the library's book, or a new book with one: as a book added by its bare ISBN, so the ISBN that
    // was read is the copy's own, with the edition's year and publisher (#395). Another copy of a book this
    // scan made is a copy of that book. A barcode seen is a copy one has, also of an ISBN one has a copy with.
    [[nodiscard]] std::expected<Became, Failure> operator()(const ScanDecision::CopyOfNewBook &another) const {
        IsbnLookup::Found found = *looked.found;
        found.mine.book = before.at(another.first).book;
        return added(found);
    }
    template <typename Copy> [[nodiscard]] std::expected<Became, Failure> operator()(const Copy & /*copyOrBook*/) const {
        return added(*looked.found);
    }

private:
    [[nodiscard]] std::expected<Became, Failure> added(const IsbnLookup::Found &found) const {
        return IsbnLookup::add(library, found, IsbnLookup::Again::Yes, spot).transform([](const IsbnLookup::Added &made) {
            return Became{.state = Finding::State::Added, .copy = made.copy.id, .book = made.book};
        });
    }
};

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
                                                            const QStringList &spots) {
    QList<Looked> looked;
    Asked asked;
    for (qsizetype photo = 0; photo < std::ssize(photos); ++photo) {
        const auto readings = reader(photos[photo]);
        if (!readings)
            return std::unexpected(readings.error());
        for (const Scans::Reading &reading : *readings)
            looked.append({.photo = photo, .reading = reading, .found = lookedUp(library, catalogs, asked, reading.read)});
    }
    ScanDecision::Scene scene{.seen = {}, .spots = spots, .copies = ScanStanding::copies(library)};
    for (const Looked &one : std::as_const(looked))
        scene.seen << seenAs(one);
    const ScanDecision::Decided decided = ScanDecision::decide(scene);

    auto scan = Scans::start(library, photos, spots);
    if (!scan)
        return std::unexpected(scan.error());
    QList<Became> became;
    for (qsizetype place = 0; place < looked.size(); ++place) {
        const Looked &one = looked.at(place);
        auto done = std::visit(Doing{.library = library, .looked = one, .spot = spots.value(one.photo), .before = became},
                               decided.outcomes.at(place));
        if (!done)
            return std::unexpected(done.error());
        const auto finding = Scans::record(library, {.id = 0,
                                                     .scan = scan->id,
                                                     .photo = scan->photos.at(one.photo).id,
                                                     .area = one.reading.area,
                                                     .read = one.reading.read,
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
    return Ran{.scan = std::move(*scan), .problems = problemsOf(looked), .notSeen = copiesOf(library, decided.notSeen)};
}
