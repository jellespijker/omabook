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

QVariantList CopyDesk::spots() const {
    const Library *const library = m_library();
    QVariantList spots;
    if (library == nullptr)
        return spots;
    const SpotTree tree(*library);
    for (const Spot &spot : tree.all())
        spots << QVariantMap{{u"id"_s, spot.id}, {u"path"_s, tree.pathText(spot.id)}};
    return spots;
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
