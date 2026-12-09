#include "scansettling.h"

#include <functional>

#include "asread.h"
#include "bookmatch.h"
#include "copyops.h"
#include "library.h"
#include "papercopies.h"
#include "scandecision.h"
#include "scanstanding.h"

namespace {

using Scans::Finding;

// What was found out about what was typed: what the rules are told of it,
// and how the new book is made should they say it is one.
struct Looked {
    std::expected<ScanDecision::Known, Finding::Why> known;
    std::function<std::expected<IsbnLookup::Added, Failure>(Library &)> make;
    QStringList problems;
    CopyDetails edition; // what an ISBN typed says of the copy: the ISBN, and the catalog's year and publisher
};

[[nodiscard]] Looked unsure(Finding::Why why, const QStringList &problems = {}) {
    return {.known = std::unexpected(why), .make = {}, .problems = problems, .edition = {}};
}

// A catalog's answer taken: the library's book of it, or the new book it would be.
[[nodiscard]] Looked sure(const IsbnLookup::Found &found) {
    const BookMeta &meta = found.candidate.meta;
    return {.known = ScanDecision::Known{.book = found.mine.book,
                                         .work = Library::entryKeys({}, {}, meta.title, meta.authors).value(0, found.isbn)},
            .make = [found](Library &library) { return IsbnLookup::add(library, found); },
            .problems = found.problems,
            .edition = IsbnLookup::editionOf(found)};
}

[[nodiscard]] std::expected<Looked, Failure> looked(const Library &library, const ScanSettling::Isbn &typed,
                                                    const IsbnLookup::Catalogs &catalogs) {
    const auto found = IsbnLookup::find(library, typed.isbn, catalogs);
    if (found)
        return sure(*found);
    switch (found.error().code()) {
    case Failure::Code::IsbnUnknown:
        return unsure(Finding::Why::Unknown);
    case Failure::Code::IsbnNotLookedUp:
        return unsure(Finding::Why::NotLookedUp, {found.error().arguments().value(1)});
    default:
        // What is no ISBN, and a lookup that could not happen at all, change nothing.
        return std::unexpected(found.error());
    }
}

[[nodiscard]] std::expected<Looked, Failure> looked(const Library &library, const ScanSettling::Title &typed,
                                                    const IsbnLookup::Catalogs &catalogs) {
    BookMeta details;
    details.title = typed.title.simplified();
    details.authors = typed.authors;
    if (details.title.isEmpty())
        return std::unexpected(Failure(Failure::Code::BookNeedsTitle));
    // The library is searched first: its own book gains the copy, and nobody is asked.
    if (const qint64 mine = AsRead::mine(library, details.title, details.authors); mine > 0)
        return Looked{.known = ScanDecision::Known{.book = mine, .work = {}},
                      .make =
                          [mine](Library &into) {
                              return PaperCopies::add(into, mine).transform([mine](const PaperCopy &copy) {
                                  return IsbnLookup::Added{.isbn = {}, .book = mine, .newBook = false, .copy = copy, .title = {}};
                              });
                          },
                      .problems = {},
                      .edition = {}};
    // Taken as typed, the reading is trusted: nobody is asked what the book is.
    if (typed.asTyped)
        return Looked{.known = ScanDecision::Known{.book = 0, .work = details.title},
                      .make = [details](Library &into) { return AsRead::add(into, details.title, details.authors); },
                      .problems = {},
                      .edition = {}};
    const BookOps::LookUp answer = catalogs ? catalogs(details) : BookOps::lookUp(library, Book{.meta = details}, false);
    if (!answer.error.isEmpty())
        return std::unexpected(Failure::said(answer.error));
    QList<BookMeta> answers;
    for (const MetaCandidate &candidate : answer.candidates)
        answers << candidate.meta;
    const auto agreed = ScanDecision::agreeing({.title = details.title, .authors = details.authors}, answers, answer.problems.isEmpty());
    if (!agreed)
        return unsure(agreed.error(), answer.problems);
    // The catalog may know the book by more than was typed: the library is asked once more, for its answer.
    const MetaCandidate &taken = answer.candidates.at(*agreed);
    return sure({.isbn = {},
                 .candidate = taken,
                 .mine = BookMatch::find(library, {BookMatch::Known{.gid = {}, .meta = taken.meta, .identifiers = {}}}).first(),
                 .problems = answer.problems});
}

// Does what the rules said of a finding corrected, in a photo of `spot`, and
// answers the finding as it then is; `settled` learns the book of its copy.
struct Settling {
    Library &library; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    qint64 finding = 0;
    const Looked &found;            // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const QString &spot;            // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    ScanSettling::Settled &settled; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context

    [[nodiscard]] std::expected<Finding, Failure> operator()(const ScanDecision::Wait &wait) const {
        return Scans::waits(library, finding, wait.why);
    }
    [[nodiscard]] std::expected<Finding, Failure> operator()(const ScanDecision::MovedOrSecond &asked) const {
        const auto elsewhere = PaperCopies::copy(library, asked.copy);
        settled.book = elsewhere ? elsewhere->book : 0;
        return Scans::waits(library, finding, Finding::Why::Moved, asked.copy);
    }
    [[nodiscard]] std::expected<Finding, Failure> operator()(const ScanDecision::ThisCopy &there) const {
        const auto copy = ScanStanding::stand(library, there, spot, found.edition);
        if (!copy)
            return std::unexpected(copy.error());
        settled.book = copy->book;
        return Scans::seen(library, finding, copy->id);
    }
    // Never so of one reading, with no other to be the same as: it waits on.
    [[nodiscard]] std::expected<Finding, Failure> operator()(const ScanDecision::SameAs & /*same*/) const {
        return (*this)(ScanDecision::Wait{.why = Finding::Why::Unknown});
    }
    // A copy of the library's book or a new book: what was found out says how
    // either is made, an ISBN's as a bare ISBN's is (so its copy is kept as that
    // ISBN's), and it stands in the photo's spot.
    template <typename Copy> [[nodiscard]] std::expected<Finding, Failure> operator()(const Copy & /*copyOrBook*/) const {
        const auto made = found.make(library);
        if (!made)
            return std::unexpected(made.error());
        settled.book = made->book;
        settled.newBook = made->newBook;
        if (!spot.isEmpty() && made->copy.details.spot != spot)
            if (const auto placed =
                    CopyOps::change(library, made->copy.id,
                                    CopyOps::Said{.isbn = {}, .edition = {}, .publisher = {}, .note = {}, .year = {}, .spot = spot});
                !placed)
                return std::unexpected(placed.error());
        return Scans::added(library, finding, made->copy.id);
    }
};

} // namespace

std::expected<ScanSettling::Settled, Failure> ScanSettling::correct(Library &library, qint64 finding, const Typed &typed,
                                                                    const IsbnLookup::Catalogs &catalogs) {
    const auto waiting = Scans::finding(library, finding);
    if (!waiting)
        return std::unexpected(Failure(Failure::Code::NoSuchFinding, {QString::number(finding)}));
    if (waiting->state != Finding::State::Waiting)
        return std::unexpected(Failure(Failure::Code::FindingNotWaiting, {QString::number(finding)}));
    const auto found = std::visit([&](const auto &one) { return looked(library, one, catalogs); }, typed);
    if (!found)
        return std::unexpected(found.error());

    // The rules say what becomes of it, as they do of a reading: here of one,
    // with nothing else seen beside it, in its photo's spot.
    const QString spot = ScanStanding::spotOf(library, *waiting);
    const ScanDecision::Seen seen{
        .reading = {.area = waiting->area, .read = Scans::BarcodeRead{.isbn = found->edition.isbn}}, .looked = found->known, .photo = 0};
    const ScanDecision::Outcome outcome =
        ScanDecision::decide({.seen = {seen}, .spots = {spot}, .copies = ScanStanding::copies(library)}).outcomes.first();
    Settled settled{.finding = *waiting, .book = 0, .newBook = false, .problems = found->problems};
    const auto became =
        std::visit(Settling{.library = library, .finding = finding, .found = *found, .spot = spot, .settled = settled}, outcome);
    if (!became)
        return std::unexpected(became.error());
    settled.finding = *became;
    return settled;
}

std::expected<ScanSettling::Settled, Failure> ScanSettling::answer(const Library &library, qint64 finding, Answer answer) {
    const auto waiting = Scans::finding(library, finding);
    if (!waiting)
        return std::unexpected(Failure(Failure::Code::NoSuchFinding, {QString::number(finding)}));
    if (waiting->state != Finding::State::Waiting)
        return std::unexpected(Failure(Failure::Code::FindingNotWaiting, {QString::number(finding)}));
    if (waiting->why != Finding::Why::Moved)
        return std::unexpected(Failure(Failure::Code::FindingNotWaiting, {QString::number(finding)}));
    const auto elsewhere = PaperCopies::copy(library, waiting->copy);
    if (!elsewhere)
        return std::unexpected(Failure(Failure::Code::NoSuchCopy, {QString::number(waiting->copy)}));
    const QString spot = ScanStanding::spotOf(library, *waiting);
    const QString isbn = std::get<Scans::BarcodeRead>(waiting->read).isbn;
    Settled settled{.finding = *waiting, .book = elsewhere->book, .newBook = false, .problems = {}};
    std::expected<Finding, Failure> became = std::unexpected(Failure(Failure::Code::NoSuchCopy, {QString::number(waiting->copy)}));
    if (answer == Answer::Moved) {
        // It is the copy that stood elsewhere: it stands here now, and gains the ISBN read when it had none.
        CopyDetails read;
        read.isbn = isbn;
        const ScanDecision::ThisCopy moved{
            .copy = elsewhere->id, .completes = !isbn.isEmpty() && elsewhere->details.isbn.isEmpty(), .places = true};
        if (const auto copy = ScanStanding::stand(library, moved, spot, read); copy)
            became = Scans::seen(library, finding, copy->id);
        else
            became = std::unexpected(copy.error());
    } else {
        // Another copy, standing here: of the edition read, as the one elsewhere says it when that is of the same ISBN.
        CopyDetails second = elsewhere->details.isbn == isbn ? elsewhere->details : CopyDetails{};
        second.isbn = isbn;
        second.note.clear();
        second.spot = spot;
        if (const auto copy = CopyOps::add(library, elsewhere->book, CopyOps::Said::of(second)); copy)
            became = Scans::added(library, finding, copy->id);
        else
            became = std::unexpected(copy.error());
    }
    if (!became)
        return std::unexpected(became.error());
    settled.finding = *became;
    return settled;
}
