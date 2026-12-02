#include "scansettling.h"

#include <functional>

#include "asread.h"
#include "bookmatch.h"
#include "library.h"
#include "papercopies.h"
#include "scandecision.h"

namespace {

using Scans::Finding;

// What was found out about what was typed: what the rules are told of it,
// and how the new book is made should they say it is one.
struct Looked {
    std::expected<ScanDecision::Known, Finding::Why> known;
    std::function<std::expected<IsbnLookup::Added, Failure>(Library &)> make;
    QStringList problems;
};

[[nodiscard]] Looked unsure(Finding::Why why, const QStringList &problems = {}) {
    return {.known = std::unexpected(why), .make = {}, .problems = problems};
}

// A catalog's answer taken: the library's book of it, or the new book it would be.
[[nodiscard]] Looked sure(const IsbnLookup::Found &found) {
    const BookMeta &meta = found.candidate.meta;
    return {.known = ScanDecision::Known{.book = found.mine.book,
                                         .work = Library::entryKeys({}, {}, meta.title, meta.authors).value(0, found.isbn)},
            .make = [found](Library &library) { return IsbnLookup::add(library, found); },
            .problems = found.problems};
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
                      .problems = {}};
    // Taken as typed, the reading is trusted: nobody is asked what the book is.
    if (typed.asTyped)
        return Looked{.known = ScanDecision::Known{.book = 0, .work = details.title},
                      .make = [details](Library &into) { return AsRead::add(into, details.title, details.authors); },
                      .problems = {}};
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

    // The rules say what becomes of it, as they do of a reading: here of one, with nothing else seen beside it.
    const ScanDecision::Outcome outcome =
        ScanDecision::decide({{.reading = {.area = waiting->area, .read = waiting->read}, .looked = found->known}}).outcomes.first();
    Settled settled{.finding = *waiting, .book = 0, .newBook = false, .problems = found->problems};
    if (const auto *const waits = std::get_if<ScanDecision::Wait>(&outcome)) {
        const auto still = Scans::waits(library, finding, waits->why);
        if (!still)
            return std::unexpected(still.error());
        settled.finding = *still;
        return settled;
    }
    // A copy of the library's book or a new book: what was found out says how
    // either is made, an ISBN's as a bare ISBN's is (so its copy is kept as that ISBN's).
    const auto made = found->make(library);
    if (!made)
        return std::unexpected(made.error());
    settled.book = made->book;
    settled.newBook = made->newBook;
    const auto added = Scans::added(library, finding, made->copy.id);
    if (!added)
        return std::unexpected(added.error());
    settled.finding = *added;
    return settled;
}
