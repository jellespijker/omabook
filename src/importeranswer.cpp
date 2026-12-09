#include "importeranswer.h"

#include <QFileInfo>
#include <QJsonObject>

#include "bookadmission.h"
#include "formats.h"
#include "library.h"
#include "scriptplugin.h"

using namespace Qt::StringLiterals;

namespace {

// The details answered, laid over the book's own. True when they changed it.
bool layDetails(Library &library, const Book &book, QJsonObject given) {
    given.remove(u"file"_s);
    if (given.isEmpty())
        return false;
    QJsonObject merged = book.meta.toJson();
    for (auto it = given.begin(); it != given.end(); ++it)
        merged.insert(it.key(), it.value());
    const BookMeta meta = BookMeta::fromJson(merged);
    return !meta.title.isEmpty() && library.setMeta(book.id, meta);
}

// The file answered, as a real path under the plugin's data/ folder; empty,
// with why, when it may not stand in for the book's.
QString replacement(const Book &book, const ScriptPlugin &plugin, const QJsonValue &answered, QString *problem) {
    const QString &name = plugin.manifest().name;
    if (!plugin.manifest().permissions.contains(u"books"_s)) {
        *problem = name + u" answered a file for \"%1\", which needs the \"books\" permission in plugin.json."_s.arg(book.meta.title);
        return {};
    }
    QString file = answered.isString() ? plugin.dataFile(answered.toString()) : QString();
    if (file.isEmpty() || !QFileInfo(file).isFile()) {
        *problem = name
                   + u" answered \"%1\" as the file of \"%2\", which is not a file under its data/ folder."_s.arg(
                       answered.toVariant().toString(), book.meta.title);
        return {};
    }
    // A new version of a file the book came with, not another format beside it.
    if (!book.formats.contains(Formats::extension(file))) {
        *problem = name
                   + u" answered a .%1 file for \"%2\", which came in as %3."_s.arg(Formats::extension(file), book.meta.title,
                                                                                    book.formats.join(u", "_s));
        return {};
    }
    return file;
}

} // namespace

ImporterAnswer::Outcome ImporterAnswer::apply(Library &library, qint64 id, const ScriptPlugin &plugin, const QJsonValue &answer) {
    Outcome outcome;
    const auto book = library.book(id);
    if (!book || !answer.isObject())
        return outcome;
    const QJsonObject given = answer.toObject();
    outcome.details = layDetails(library, *book, given);
    if (!given.contains(u"file"_s))
        return outcome;
    const QString file = replacement(*book, plugin, given.value(u"file"_s), &outcome.problem);
    if (file.isEmpty())
        return outcome;
    const auto put = BookAdmission::addFormat(library, id, file, Library::SameFormat::Trash);
    if (!put) {
        outcome.problem = plugin.manifest().name + u": "_s + put.error().text();
        return outcome;
    }
    outcome.file = true;
    // In its place, and still not a book Omabook can read: the plugin hears why.
    if (*put)
        outcome.problem = plugin.manifest().name + u": "_s + (*put)->text();
    return outcome;
}
