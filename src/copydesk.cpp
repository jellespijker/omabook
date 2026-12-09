#include "copydesk.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <expected>
#include <optional>
#include <utility>

#include "copyops.h"
#include "failure.h"
#include "library.h"
#include "numberoptions.h"
#include "papercopies.h"
#include "spots.h"

using namespace Qt::StringLiterals;

namespace {

// What is known of a copy beside what it is called, in a line: "ISBN 9780306406157 · Harper · 1974 · signed".
[[nodiscard]] QString aboutOf(const QJsonObject &copy) {
    const QString name = copy.value("name"_L1).toString();
    QStringList known;
    if (const QString isbn = copy.value("isbn"_L1).toString(); !isbn.isEmpty())
        known << CopyDesk::tr("ISBN %1").arg(isbn);
    for (const QLatin1StringView field : {"edition"_L1, "publisher"_L1})
        if (const QString said = copy.value(field).toString(); !said.isEmpty() && said != name)
            known << said;
    if (const int year = copy.value("year"_L1).toInt(); year > 0)
        known << QString::number(year);
    if (const QString note = copy.value("note"_L1).toString(); !note.isEmpty() && note != name)
        known << note;
    return known.join(u" · "_s);
}

// The fields as typed, as the operations take them; refused when the year is no number.
[[nodiscard]] std::expected<CopyOps::Said, Failure> saidBy(QVariantMap details) {
    if (details.contains(u"year"_s)) {
        const QString typed = details.value(u"year"_s).toString().trimmed();
        const auto year = typed.isEmpty() ? std::optional<qint64>(0) : Numbers::whole(typed, 0, 9999);
        if (!year)
            return std::unexpected(Failure(Failure::Code::NotAYear, {typed}));
        details.insert(u"year"_s, *year);
    }
    return CopyOps::Said::from(details);
}

// A spot changed, said in the window's words: `line` with its path as it is now, or why not.
[[nodiscard]] QVariantMap saidOf(const Library &library, const std::expected<Spot, Failure> &done, const QString &line) {
    if (!done)
        return {{u"problem"_s, done.error().text()}};
    return {{u"said"_s, line.arg(SpotTree(library).pathText(done->id))}};
}

} // namespace

CopyDesk::CopyDesk(LibraryOf library, QObject *parent) : QObject(parent), m_library(std::move(library)) {}

QVariantList CopyDesk::of(qint64 bookId) const {
    const Library *const library = m_library();
    QVariantList copies;
    if (library == nullptr)
        return copies;
    const SpotTree spots(*library);
    for (const QJsonValue described : CopyOps::of(*library, bookId)) {
        QVariantMap copy = described.toObject().toVariantMap();
        copy.insert(u"about"_s, aboutOf(described.toObject()));
        // The spot it stands in, which the dialog offers: the one it was put in, or the nearest above that one still there.
        copy.insert(u"spot"_s, spots.standing(copy.value(u"spot"_s).toString()));
        copies << copy;
    }
    return copies;
}

int CopyDesk::count(qint64 bookId) const {
    const Library *const library = m_library();
    return library == nullptr ? 0 : static_cast<int>(PaperCopies::of(*library, bookId).size());
}

QString CopyDesk::add(qint64 bookId, const QVariantMap &details) {
    const Library *const library = m_library();
    const auto said = saidBy(details);
    if (library == nullptr || !said)
        return said ? QString() : said.error().text();
    const auto added = CopyOps::add(*library, bookId, *said);
    if (!added)
        return added.error().text();
    emit wrote();
    return {};
}

QString CopyDesk::change(qint64 copyId, const QVariantMap &details) {
    const Library *const library = m_library();
    const auto said = saidBy(details);
    if (library == nullptr || !said)
        return said ? QString() : said.error().text();
    const auto changed = CopyOps::change(*library, copyId, *said);
    if (!changed)
        return changed.error().text();
    emit wrote();
    return {};
}

QVariantList CopyDesk::spots(const QString &outside) const {
    const Library *const library = m_library();
    QVariantList spots;
    if (library == nullptr)
        return spots;
    const SpotTree tree(*library);
    for (const Spot &spot : tree.all())
        if (outside.isEmpty() || !tree.within(spot.id, outside))
            spots << QVariantMap{
                {u"id"_s, spot.id}, {u"path"_s, tree.pathText(spot.id)}, {u"name"_s, spot.name}, {u"parent"_s, tree.standing(spot.parent)}};
    return spots;
}

QString CopyDesk::standing(const QString &id) const {
    const Library *const library = m_library();
    return library == nullptr ? QString() : SpotTree(*library).standing(id);
}

QVariantMap CopyDesk::addSpot(const QString &path, const QString &in) {
    const Library *const library = m_library();
    if (library == nullptr)
        return {};
    const auto added = Spots::add(*library, path, in);
    if (!added)
        return {{u"problem"_s, added.error().text()}};
    return {{u"id"_s, added->id}};
}

QVariantMap CopyDesk::renameSpot(const QString &id, const QString &name) {
    const Library *const library = m_library();
    if (library == nullptr)
        return {};
    QVariantMap said = saidOf(*library, Spots::rename(*library, id, name), tr("Renamed: %1."));
    if (said.contains(u"said"_s))
        emit wrote();
    return said;
}

QVariantMap CopyDesk::moveSpot(const QString &id, const QString &into) {
    const Library *const library = m_library();
    if (library == nullptr)
        return {};
    QVariantMap said = saidOf(*library, Spots::move(*library, id, into), tr("Moved: %1."));
    if (said.contains(u"said"_s))
        emit wrote();
    return said;
}

QVariantMap CopyDesk::removeSpot(const QString &id) {
    const Library *const library = m_library();
    if (library == nullptr)
        return {};
    const auto removed = Spots::remove(*library, id);
    if (!removed)
        return {{u"problem"_s, removed.error().text()}};
    emit wrote();
    const QString into = SpotTree(*library).pathText(removed->into);
    // "Removed Study › Left cabinet. What stood in it is now in Study."
    return {{u"said"_s, into.isEmpty()
                            ? tr("Removed %1. What stood in it is now in no spot, and the spots in it are at the top.").arg(removed->path)
                            : tr("Removed %1. What stood in it is now in %2.").arg(removed->path, into)}};
}

QString CopyDesk::remove(qint64 copyId) {
    const Library *const library = m_library();
    if (library == nullptr)
        return {};
    const auto removed = CopyOps::remove(*library, copyId);
    if (!removed)
        return removed.error().text();
    emit wrote();
    return {};
}
