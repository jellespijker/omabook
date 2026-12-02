#include "changelogcopies.h"

#include <QHash>
#include <QSqlQuery>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <algorithm>
#include <optional>
#include <tuple>
#include <utility>

#include "booklinks.h"
#include "changelog.h"
#include "changelogfields.h"
#include "hlc.h"
#include "papercopies.h"
#include "replication.h"
#include "spacereducer.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

constexpr auto entity = "copy"_L1;

// Whether the log says it is removed: a removal later than anything else said of it (SpaceReducer::isRemoved).
[[nodiscard]] bool isRemoved(const ChangeLogFields::Map &existing) {
    const auto removed = existing.constFind(u"removed"_s);
    if (removed == existing.cend() || removed->value != "1"_L1)
        return false;
    return std::ranges::all_of(existing, [&removed](const ChangeLogFields::Logged &field) {
        return std::tie(field.hlc, field.device) <= std::tie(removed->hlc, removed->device);
    });
}

// The ids that are one book, read from the log when one is first asked about: seldom, and then once for a write.
class SameBooks {
public:
    explicit SameBooks(const Library &library) : m_library(&library) {}

    [[nodiscard]] bool same(const QString &one, const QString &other) {
        if (one == other)
            return true;
        if (!m_canonical)
            m_canonical = SpaceReducer::sameAs(BookLinks::trusted(Replication::operations(*m_library, Replication::Part::Links)));
        return m_canonical->value(one, one) == m_canonical->value(other, other);
    }

private:
    const Library *m_library;
    std::optional<QHash<QString, QString>> m_canonical;
};

void syncRowToLog(const Library &library, const PaperCopy &copy, bool baseline, SameBooks &books) {
    const QString gid = PaperCopies::globalId(library, copy.id);
    const QString bookGid = Spaces::bookId(library, copy.book);
    if (gid.isEmpty() || bookGid.isEmpty())
        return;
    ChangeLogFields::Context ctx{
        &library, Spaces::personalSpace(library), QString(entity), gid, ChangeLogFields::logged(library, QString(entity), gid), baseline};
    // Its own time is when it was added; a change since takes a new one (ChangeLogFields::write).
    const qint64 hlc = Hlc::normalize(copy.added);
    // The book another computer said it is of, by another of that book's ids, is this book: nothing new.
    const auto said = ctx.existing.constFind(u"book"_s);
    if (said == ctx.existing.cend() || said->own || !books.same(said->value, bookGid))
        ChangeLogFields::write(ctx, u"book"_s, bookGid, hlc);
    // When it was added is said once: a computer that made the same copy by itself (a book's first) says nothing new.
    if (!ctx.existing.contains(u"added"_s))
        ChangeLogFields::write(ctx, u"added"_s, QString::number(copy.added), hlc);
}

// One removed on purpose: its tombstone, unless it has one or never reached the log.
void tombstone(const Library &library, const QString &gid) {
    if (gid.isEmpty())
        return;
    const ChangeLogFields::Map existing = ChangeLogFields::logged(library, QString(entity), gid);
    if (existing.isEmpty() || isRemoved(existing))
        return;
    ChangeLog::append(library, {Spaces::personalSpace(library), QString(entity), gid, u"removed"_s, u"1"_s, Spaces::tickHlc(library)});
}

} // namespace

void ChangeLogCopies::syncToLog(const Library &library, bool baseline) {
    // Those a library brought up to date was given have no name yet when the log is first written after.
    PaperCopies::nameMigrated(library);
    SameBooks books(library);
    for (const PaperCopy &copy : PaperCopies::all(library))
        syncRowToLog(library, copy, baseline, books);
}

void ChangeLogCopies::syncRowsToLog(const Library &library, const QList<qint64> &ids, const QList<qint64> &removed) {
    SameBooks books(library);
    for (const qint64 id : ids)
        if (const auto copy = PaperCopies::copy(library, id))
            syncRowToLog(library, *copy, false, books);
    for (const qint64 id : removed)
        tombstone(library, PaperCopies::globalId(library, id));
}

bool ChangeLogCopies::knows(const Library &library, const QString &globalId) {
    return !ChangeLogFields::logged(library, QString(entity), globalId).isEmpty();
}

ChangeLogCopies::Of ChangeLogCopies::of(const Library &library, qint64 book) {
    const QString bookGid = Spaces::bookId(library, book);
    QStringList named;
    for (QSqlQuery query = ChangeLog::query(library,
                                            u"SELECT DISTINCT i.name FROM live_ops AS o JOIN log_ids AS i ON i.id = o.id "
                                            "WHERE o.entity = 'copy' AND o.field = 'book' AND o.value = ? ORDER BY i.name"_s,
                                            {bookGid});
         query.next();)
        named << query.value(0).toString();
    Of said{.copies = {}, .any = !named.isEmpty()};
    for (const QString &gid : std::as_const(named)) {
        const ChangeLogFields::Map existing = ChangeLogFields::logged(library, QString(entity), gid);
        // Still of this book, as the latest word of it says, and not removed.
        if (existing.value(u"book"_s).value == bookGid && !isRemoved(existing))
            said.copies << PaperCopies::Said{.id = gid, .book = book, .added = existing.value(u"added"_s).value.toLongLong()};
    }
    return said;
}
