#include "referenceops.h"

#include <QJsonArray>
#include <algorithm>

#include "graphcontext.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QJsonObject waitingJson(const ReferenceLookup::Waiting &one) {
    QJsonArray candidates;
    for (const LookedUp::Page &page : one.candidates)
        candidates << page.toJson();
    return {{"thing", one.thing.id}, {"name", one.thing.name}, {"work", one.work}, {"candidates", candidates}};
}

// The work that waits on a thing the reader knows: the one named, or the only one.
[[nodiscard]] std::expected<ReferenceLookup::Waiting, QString> waitingOn(const Library &library, qint64 thing, const QString &work,
                                                                         const ReferenceLookup::Works &works) {
    const QList<ReferenceLookup::Waiting> all = ReferenceLookup::waiting(library, GraphContext::readerKnows(library), works);
    std::optional<ReferenceLookup::Waiting> found;
    for (const ReferenceLookup::Waiting &one : all) {
        if (one.thing.id != thing || (!work.isEmpty() && one.work != work))
            continue;
        // Two works wait on it: which is meant must be said.
        if (found)
            return std::unexpected(Failure(Failure::Code::HistoryNotLookedUp).text());
        found = one;
    }
    if (!found)
        return std::unexpected(Graph(library).node(thing) ? Failure(Failure::Code::HistoryNotLookedUp).text()
                                                          : Failure(Failure::Code::NoThingNumbered, {QString::number(thing)}).text());
    return *found;
}

} // namespace

QJsonObject ReferenceOps::waiting(const Library &library, const ReferenceLookup::Works &works) {
    QJsonArray list;
    for (const ReferenceLookup::Waiting &one : ReferenceLookup::waiting(library, GraphContext::readerKnows(library), works))
        list << waitingJson(one);
    return {{"waiting", list}};
}

std::expected<QJsonObject, QString> ReferenceOps::pick(const Library &library, qint64 thing, const QString &work, const QString &id,
                                                       const ReferenceLookup::Works &works) {
    const auto one = waitingOn(library, thing, work, works);
    if (!one)
        return std::unexpected(one.error());
    const auto done = ReferenceLookup::pick(library, thing, one->work, id, works);
    if (!done)
        return std::unexpected(done.error().text());
    return QJsonObject{{"thing", thing}, {"name", one->thing.name}, {"work", one->work}, {"placed", done->placed}};
}

std::expected<QJsonObject, QString> ReferenceOps::refuse(const Library &library, qint64 thing, const QString &work,
                                                         const ReferenceLookup::Works &works) {
    const auto one = waitingOn(library, thing, work, works);
    if (!one)
        return std::unexpected(one.error());
    if (const auto refused = ReferenceLookup::refuse(library, thing, one->work); !refused)
        return std::unexpected(refused.error().text());
    return QJsonObject{{"thing", thing}, {"name", one->thing.name}, {"work", one->work}, {"refused", true}};
}
