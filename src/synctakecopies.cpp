#include "synctakecopies.h"

#include <QList>
#include <QMap>
#include <algorithm>
#include <optional>

#include "changelog.h"
#include "changelogcopies.h"
#include "hlc.h"
#include "papercopies.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

// One take in progress.
struct Taking {
    Library &library;                    // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived stack context
    const SyncTakeCopies::Log &log;      // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived stack context
    const QHash<QString, qint64> &books; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived stack context
    bool dryRun = false;
    QHash<qint64, qsizetype> before; // the books whose copies change, and how many each had
    QHash<qint64, qsizetype> copies; // and how many each has once they have
    QSet<qint64> spoken;             // the books here the log knows a copy of, removed or not

    [[nodiscard]] QString standsFor(const QString &gid) const { return log.same.value(gid, gid); }
    [[nodiscard]] qint64 bookOf(const ReducedCopy &copy) const { return books.value(standsFor(copy.fields.value(u"book"_s).value)); }
    // A book gains a copy (1) or loses one (-1).
    void count(qint64 book, qsizetype change) {
        if (!before.contains(book)) {
            before.insert(book, PaperCopies::of(library, book).size());
            copies.insert(book, before.value(book));
        }
        copies[book] += change;
    }
};

void fold(ReducedCopy &into, const ReducedCopy &from) {
    into.alive = std::max(into.alive, from.alive);
    into.removed = std::max(into.removed, from.removed);
    for (auto field = from.fields.cbegin(); field != from.fields.cend(); ++field)
        into.fields[field.key()] = std::max(into.fields.value(field.key()), field.value());
}

// What a copy the log speaks of is called here. A book's first copy as
// another computer called it, by an id of the book this one doesn't know the
// book by, is this computer's own first copy of that book, when it has or
// had one.
[[nodiscard]] QString calledHere(const Taking &taking, const QString &gid) {
    const QString ofBook = gid.mid(2);
    if (!gid.startsWith("p:"_L1) || !taking.log.same.contains(ofBook) || PaperCopies::numberOf(taking.library, gid) > 0)
        return gid;
    const qint64 book = taking.books.value(taking.standsFor(ofBook));
    const QString own = book > 0 ? PaperCopies::firstId(taking.library, book) : QString();
    return !own.isEmpty() && PaperCopies::numberOf(taking.library, own) > 0 ? own : gid;
}

// The copies as the log says them, each by what it is called here.
[[nodiscard]] QMap<QString, ReducedCopy> copiesHere(const Taking &taking) {
    QMap<QString, ReducedCopy> copies;
    for (auto copy = taking.log.merged.copies.cbegin(); copy != taking.log.merged.copies.cend(); ++copy)
        fold(copies[calledHere(taking, copy.key())], *copy);
    return copies;
}

// The copy as the log says it, of `book`: when it was added, as the log
// says, else when it was here, else now; and what sets it apart, each field
// as the log says it, the rest as it is here.
[[nodiscard]] PaperCopies::Said saidOf(const Taking &taking, const QString &gid, const ReducedCopy &copy, qint64 book,
                                       const std::optional<PaperCopy> &here) {
    PaperCopies::Said said{.id = gid,
                           .book = book,
                           .added = here ? here->added : Spaces::wallSeconds(taking.library),
                           .details = here ? here->details : CopyDetails{}};
    if (const auto added = copy.fields.constFind(u"added"_s); added != copy.fields.cend())
        said.added = added->value.toLongLong();
    for (auto field = copy.fields.cbegin(); field != copy.fields.cend(); ++field)
        ChangeLogCopies::setDetail(said.details, field.key(), field->value);
    return said;
}

// One copy, made, moved or removed here as the log says it is.
void takeCopy(Taking &taking, const QString &gid, const ReducedCopy &copy) {
    const qint64 number = PaperCopies::numberOf(taking.library, gid);
    const std::optional<PaperCopy> here = number > 0 ? PaperCopies::copy(taking.library, number) : std::nullopt;
    const qint64 book = taking.bookOf(copy);
    if (book > 0)
        taking.spoken.insert(book);
    if (SpaceReducer::isRemoved(copy.alive, copy.removed)) {
        if (here)
            taking.count(here->book, -1);
        if (here && !taking.dryRun)
            PaperCopies::drop(taking.library, gid);
        return;
    }
    // One of a book this side doesn't have waits for the book.
    if (book <= 0)
        return;
    const PaperCopies::Said said = saidOf(taking, gid, copy, book, here);
    if (!here || here->book != book) {
        taking.count(book, 1);
        if (here)
            taking.count(here->book, -1);
    } else if (here->added == said.added && here->details == said.details) {
        return;
    }
    if (!taking.dryRun)
        PaperCopies::take(taking.library, said);
}

} // namespace

SyncTakeCopies::Taken SyncTakeCopies::take(Library &library, const Log &log, const QHash<QString, qint64> &books, bool dryRun) {
    Taking taking{.library = library, .log = log, .books = books, .dryRun = dryRun, .before = {}, .copies = {}, .spoken = {}};
    // One write: what it brings goes into the log once, whole.
    std::optional<Library::Batch> batch;
    if (!dryRun)
        batch.emplace(library);
    const QMap<QString, ReducedCopy> copies = copiesHere(taking);
    // In the order they were said to be added, so a copy made here has its
    // place among the book's copies where the computer that added it has it:
    // "Copy 2" there is "Copy 2" here (PaperCopies::nameOf, #395).
    QList<QMap<QString, ReducedCopy>::const_iterator> inOrder;
    for (auto copy = copies.cbegin(); copy != copies.cend(); ++copy)
        inOrder << copy;
    std::ranges::stable_sort(
        inOrder, [](const auto &one, const auto &other) { return one->fields.value(u"added"_s) < other->fields.value(u"added"_s); });
    for (const auto &copy : std::as_const(inOrder))
        takeCopy(taking, copy.key(), *copy);
    Taken taken{.changed = {}, .paper = {}, .spoken = taking.spoken};
    for (auto book = taking.before.cbegin(); book != taking.before.cend(); ++book) {
        taken.changed.insert(book.key());
        if (const bool paper = taking.copies.value(book.key()) > 0; paper != (book.value() > 0))
            taken.paper.insert(book.key(), paper);
    }
    return taken;
}

bool SyncTakeCopies::hears(const Library &library, const Taken &taken, qint64 book) {
    return !taken.spoken.contains(book) && PaperCopies::numberOf(library, PaperCopies::firstId(library, book)) == 0;
}

void SyncTakeCopies::settle(const Library &library, const Log &log, const Taken &taken, bool dryRun, SyncPlan *plan) {
    std::optional<Library::Batch> batch;
    if (!dryRun)
        batch.emplace(library);
    for (auto flipped = taken.paper.cbegin(); flipped != taken.paper.cend(); ++flipped) {
        const std::optional<Book> mine = library.book(flipped.key());
        if (!mine)
            continue;
        if (plan != nullptr)
            plan->paper(library, *mine, flipped.value());
        if (dryRun)
            continue;
        // With the time the log has of its reading, or this computer's when later.
        const QString gid = Spaces::bookId(library, mine->id);
        const qint64 at =
            std::max(SpaceReducer::readingHlc(log.merged.books.value(log.same.value(gid, gid))), Hlc::normalize(mine->readingAt));
        ChangeLog::setReadingAt(library, mine->id, at > 0 ? Hlc::seconds(at) : Spaces::wallSeconds(library));
    }
}
