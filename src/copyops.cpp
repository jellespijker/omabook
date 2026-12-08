#include "copyops.h"

#include <QJsonValue>
#include <QList>

#include "graph.h"
#include "library.h"

using namespace Qt::StringLiterals;

namespace {

// How the book is held, as the graph says it: its node there follows its copies.
[[nodiscard]] std::expected<PaperCopy, Failure> shown(const Library &library, std::expected<PaperCopy, Failure> copy) {
    if (copy)
        Graph(library).bookNode(copy->book);
    return copy;
}

[[nodiscard]] std::optional<QString> textOf(const QVariantMap &named, const QString &key) {
    return named.contains(key) ? std::optional(named.value(key).toString()) : std::nullopt;
}

// `details` standing where `spot` says, by the id of the spot it names: as
// they were (`before`) when it says nothing new, nowhere when it is empty.
[[nodiscard]] std::expected<CopyDetails, Failure> placed(const Library &library, CopyDetails details, const std::optional<QString> &spot,
                                                         const QString &before) {
    details.spot = before;
    if (!spot || spot->trimmed() == before)
        return details;
    if (spot->trimmed().isEmpty()) {
        details.spot.clear();
        return details;
    }
    const auto found = SpotTree(library).find(*spot);
    if (!found)
        return std::unexpected(found.error());
    details.spot = found->id;
    return details;
}

} // namespace

CopyOps::Said CopyOps::Said::from(const QVariantMap &named) {
    Said said{.isbn = textOf(named, u"isbn"_s),
              .edition = textOf(named, u"edition"_s),
              .publisher = textOf(named, u"publisher"_s),
              .note = textOf(named, u"note"_s),
              .year = {},
              .spot = textOf(named, u"spot"_s)};
    if (named.contains(u"year"_s))
        said.year = named.value(u"year"_s).toInt();
    return said;
}

CopyOps::Said CopyOps::Said::of(const CopyDetails &details) {
    return {.isbn = details.isbn,
            .edition = details.edition,
            .publisher = details.publisher,
            .note = details.note,
            .year = details.year,
            .spot = details.spot};
}

CopyDetails CopyOps::Said::over(CopyDetails details) const {
    details.isbn = isbn.value_or(details.isbn);
    details.edition = edition.value_or(details.edition);
    details.year = year.value_or(details.year);
    details.publisher = publisher.value_or(details.publisher);
    details.note = note.value_or(details.note);
    return details;
}

std::expected<PaperCopy, Failure> CopyOps::add(const Library &library, qint64 book, const Said &said) {
    const auto details = placed(library, said.over({}), said.spot, {});
    if (!details)
        return std::unexpected(details.error());
    return shown(library, PaperCopies::add(library, book, std::nullopt, *details));
}

std::expected<PaperCopy, Failure> CopyOps::change(const Library &library, qint64 copy, const Said &said) {
    // Read and written at once: what another program says of it meanwhile isn't written back over.
    const Library::Batch batch(library);
    const auto before = PaperCopies::copy(library, copy);
    if (!before)
        return std::unexpected(Failure(Failure::Code::NoSuchCopy, {QString::number(copy)}));
    const auto details = placed(library, said.over(before->details), said.spot, before->details.spot);
    if (!details)
        return std::unexpected(details.error());
    return shown(library, PaperCopies::change(library, copy, *details));
}

std::expected<PaperCopy, Failure> CopyOps::remove(const Library &library, qint64 copy, Loans::Lent lent, std::optional<qint64> at) {
    return shown(library, Loans::removeCopy(library, copy, lent, at));
}

QJsonObject CopyOps::described(const Library &library, const PaperCopy &copy) { return described(library, copy, SpotTree(library)); }

QJsonObject CopyOps::described(const Library &library, const PaperCopy &copy, const SpotTree &spots) {
    QJsonObject object = copy.toJson();
    object.insert("name"_L1, PaperCopies::nameOf(library, copy));
    object.insert("spot_path"_L1, spots.pathText(copy.details.spot));
    return object;
}

QJsonArray CopyOps::of(const Library &library, qint64 book) {
    const SpotTree spots(library);
    QJsonArray copies;
    for (const PaperCopy &copy : PaperCopies::of(library, book))
        copies << described(library, copy, spots);
    return copies;
}
