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

} // namespace

CopyOps::Said CopyOps::Said::from(const QVariantMap &named) {
    Said said{.isbn = textOf(named, u"isbn"_s),
              .edition = textOf(named, u"edition"_s),
              .publisher = textOf(named, u"publisher"_s),
              .note = textOf(named, u"note"_s),
              .year = {}};
    if (named.contains(u"year"_s))
        said.year = named.value(u"year"_s).toInt();
    return said;
}

CopyOps::Said CopyOps::Said::of(const CopyDetails &details) {
    return {.isbn = details.isbn, .edition = details.edition, .publisher = details.publisher, .note = details.note, .year = details.year};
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
    return shown(library, PaperCopies::add(library, book, std::nullopt, said.over({})));
}

std::expected<PaperCopy, Failure> CopyOps::change(const Library &library, qint64 copy, const Said &said) {
    // Read and written at once: what another program says of it meanwhile isn't written back over.
    const Library::Batch batch(library);
    const auto before = PaperCopies::copy(library, copy);
    if (!before)
        return std::unexpected(Failure(Failure::Code::NoSuchCopy, {QString::number(copy)}));
    return shown(library, PaperCopies::change(library, copy, said.over(before->details)));
}

std::expected<PaperCopy, Failure> CopyOps::remove(const Library &library, qint64 copy, Loans::Lent lent, std::optional<qint64> at) {
    return shown(library, Loans::removeCopy(library, copy, lent, at));
}

QJsonObject CopyOps::described(const Library &library, const PaperCopy &copy) {
    QJsonObject object = copy.toJson();
    object.insert("name"_L1, PaperCopies::nameOf(library, copy));
    return object;
}

QJsonArray CopyOps::of(const Library &library, qint64 book) {
    QJsonArray copies;
    for (const PaperCopy &copy : PaperCopies::of(library, book))
        copies << described(library, copy);
    return copies;
}
