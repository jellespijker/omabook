#include "synctakelog.h"

#include <utility>

#include "booklinks.h"
#include "logrows.h"
#include "replication.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

// A part of the log, and what of it comes after.
[[nodiscard]] QList<SpaceOperation> partWith(const Library &library, Replication::Part part, std::span<const SpaceOperation> after) {
    QList<SpaceOperation> ops = Replication::operations(library, part);
    for (const SpaceOperation &op : after)
        ops << op;
    return ops;
}

// What the one reading of the whole log folds.
class Reading {
public:
    Reading(const QHash<QString, QString> &books, const QHash<QString, QString> &things, const QString &device, const QString &peer,
            bool dryRun)
        : m_things(things), m_peer(peer), m_dryRun(dryRun), m_merged(books, things), m_mine(device), m_theirs(peer) {}

    void add(const SpaceOperation &op) {
        const bool book = op.entity == "book"_L1;
        if (book) {
            m_mine.add(op);
            m_theirs.add(op);
        }
        if (!m_dryRun || book || op.entity == "collection"_L1 || op.entity == "annotation"_L1 || op.entity == "copy"_L1)
            m_merged.add(op);
        if (!m_dryRun && op.entity == "node"_L1)
            thing(op);
    }

    // Into `log`, with each side's books folded by the links `canonical` and theirs also without.
    void finish(SyncTakeLog &log) {
        log.merged = m_merged.finish();
        log.mine = folded(m_mine, log.canonical);
        log.theirs = folded(m_theirs, log.canonical);
        log.theirsByName = folded(m_theirs, {});
        for (auto it = m_names.cbegin(); it != m_names.cend(); ++it)
            log.thingNames.insert(it.key(), it->second);
        log.theirThings = std::move(m_theirThings);
    }

private:
    [[nodiscard]] static ReducedState folded(const SpaceWritten &written, const QHash<QString, QString> &canonical) {
        SpaceFold fold(canonical, {});
        for (const SpaceOperation &op : written.operations())
            fold.add(op);
        return fold.finish();
    }

    // The things the other computer's operations are of, and the name each was given
    // (before same-as links fold them).
    void thing(const SpaceOperation &op) {
        if (op.device == m_peer && op.field != "same_as"_L1)
            m_theirThings.insert(m_things.value(op.id, op.id));
        if (op.field == "name"_L1 && op.hlc >= m_names.value(op.id).first)
            m_names.insert(op.id, {op.hlc, op.value});
    }

    const QHash<QString, QString> &m_things; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived
    const QString &m_peer;                   // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived
    bool m_dryRun;
    SpaceFold m_merged;
    SpaceWritten m_mine;
    SpaceWritten m_theirs;
    QSet<QString> m_theirThings;
    QHash<QString, std::pair<qint64, QString>> m_names;
};

} // namespace

SyncTakeLog SyncTakeLog::of(const Library &library, std::span<const SpaceOperation> incoming, const QString &peer, bool dryRun) {
    const LogRows::Unchanging unchanging(library); // read in several goes, of one log
    const QList<SpaceOperation> linking = partWith(library, Replication::Part::Links, incoming);
    // No link folds different books into one, as a wrong one made before did (#154).
    const BookLinks::Trust trust(linking);
    const QList<SpaceOperation> links = BookLinks::trusted(linking);
    SyncTakeLog log{.canonical = SpaceReducer::sameAs(links),
                    .mine = {},
                    .theirs = {},
                    .theirsByName = {},
                    .merged = {},
                    .weak = BookLinks::weaklyPaired(links),
                    .stray = StrayIdentifiers(BookLinks::trusted(partWith(library, Replication::Part::Identifiers, incoming))),
                    .sameThings = {},
                    .theirThings = {},
                    .thingNames = {}};
    if (!dryRun)
        log.sameThings = SpaceReducer::sameAs(Replication::operations(library, Replication::Part::ThingLinks), "node"_L1);
    Reading reading(log.canonical, log.sameThings, Spaces::deviceId(library), peer, dryRun);
    const auto add = [&](const SpaceOperation &op) {
        if (trust.keeps(op))
            reading.add(op);
    };
    Replication::eachOperation(library, add);
    for (const SpaceOperation &op : incoming)
        add(op);
    reading.finish(log);
    return log;
}
