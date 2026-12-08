#include "koreadersidecar.h"

#include <QDateTime>
#include <QDirIterator>
#include <QFileInfo>
#include <QVariantMap>
#include <algorithm>

#include "luatable.h"

using namespace Qt::StringLiterals;

namespace {

// KOReader's colours that Omabook has; yellow is Omabook's first, said as "".
[[nodiscard]] QString colorOf(const QString &koreader) {
    static const QStringList kept{u"blue"_s, u"green"_s, u"orange"_s, u"purple"_s};
    const QString color = koreader.trimmed().toLower();
    return kept.contains(color) ? color : QString();
}

// "2024-05-01 10:11:12", as KOReader stamps what it makes, in the device's time.
[[nodiscard]] qint64 momentOf(const QVariant &stamp) {
    const QDateTime moment = QDateTime::fromString(stamp.toString().trimmed(), u"yyyy-MM-dd HH:mm:ss"_s);
    return moment.isValid() ? moment.toSecsSinceEpoch() : 0;
}

// Where a mark is: an XPointer as it is, a page number as its digits.
[[nodiscard]] QString placeOf(const QVariant &where) {
    if (where.typeId() == QMetaType::LongLong || where.typeId() == QMetaType::Double)
        return QString::number(where.toLongLong());
    return where.typeId() == QMetaType::QString ? where.toString() : QString();
}

// What Omabook calls a mark: a highlight with a note is a margin note.
[[nodiscard]] QString kindOf(bool highlight, const QString &note) {
    if (!highlight)
        return u"bookmark"_s;
    return note.isEmpty() ? u"highlight"_s : u"margin-note"_s;
}

// A mark of KOReader's annotations list (KOReader 2024.04 and later): a
// highlight has where it starts (pos0); a bookmark has only its page.
[[nodiscard]] KoreaderSidecar::Mark annotationOf(const QVariantMap &item) {
    const QString note = item.value(u"note"_s).toString().trimmed();
    const bool highlight = item.contains(u"pos0"_s);
    const QVariant start = item.value(u"pos0"_s);
    // A paged book's pos0 is a table ({page, x, y}); its page says where it is.
    const QString page = start.typeId() == QMetaType::QString ? start.toString() : placeOf(item.value(u"page"_s));
    const QString text = item.value(u"text"_s).toString().trimmed();
    return {.id = page + u'@' + item.value(u"datetime"_s).toString(),
            .kind = kindOf(highlight, note),
            .quote = highlight ? text : item.value(u"chapter"_s).toString().trimmed(),
            .note = note,
            .color = colorOf(item.value(u"color"_s).toString()),
            .page = page,
            .created = momentOf(item.value(u"datetime"_s))};
}

// The highlights of the table KOReader kept before its annotations list,
// by page: {[page] = {[1] = {text, pos0, datetime, color}, …}}.
[[nodiscard]] QList<KoreaderSidecar::Mark> olderHighlights(const QVariantMap &byPage) {
    QList<KoreaderSidecar::Mark> marks;
    for (const auto &[pageNumber, onPage] : byPage.asKeyValueRange()) {
        for (const QVariant &each : LuaTable::listOf(onPage)) {
            const QVariantMap item = each.toMap();
            const QVariant start = item.value(u"pos0"_s);
            const QString page = start.typeId() == QMetaType::QString ? start.toString() : pageNumber;
            marks << KoreaderSidecar::Mark{.id = page + u'@' + item.value(u"datetime"_s).toString(),
                                           .kind = u"highlight"_s,
                                           .quote = item.value(u"text"_s).toString().trimmed(),
                                           .note = {},
                                           .color = colorOf(item.value(u"color"_s).toString()),
                                           .page = page,
                                           .created = momentOf(item.value(u"datetime"_s))};
        }
    }
    return marks;
}

// The bookmarks of the older table; those it kept for its highlights are left
// to the highlights table.
[[nodiscard]] QList<KoreaderSidecar::Mark> olderBookmarks(const QVariant &bookmarks) {
    QList<KoreaderSidecar::Mark> marks;
    for (const QVariant &each : LuaTable::listOf(bookmarks)) {
        const QVariantMap item = each.toMap();
        if (item.value(u"highlighted"_s).toBool())
            continue;
        const QString page = placeOf(item.value(u"page"_s));
        marks << KoreaderSidecar::Mark{.id = page + u'@' + item.value(u"datetime"_s).toString(),
                                       .kind = u"bookmark"_s,
                                       .quote = item.value(u"notes"_s).toString().trimmed(),
                                       .note = {},
                                       .color = {},
                                       .page = page,
                                       .created = momentOf(item.value(u"datetime"_s))};
    }
    return marks;
}

[[nodiscard]] QList<KoreaderSidecar::Mark> marksOf(const QVariantMap &sidecar) {
    if (sidecar.contains(u"annotations"_s)) {
        QList<KoreaderSidecar::Mark> marks;
        for (const QVariant &each : LuaTable::listOf(sidecar.value(u"annotations"_s)))
            marks << annotationOf(each.toMap());
        return marks;
    }
    return olderHighlights(sidecar.value(u"highlight"_s).toMap()) + olderBookmarks(sidecar.value(u"bookmarks"_s));
}

} // namespace

std::optional<KoreaderSidecar::Sidecar> KoreaderSidecar::read(QByteArrayView text, const QString &format) {
    const auto table = LuaTable::parse(text);
    if (!table)
        return std::nullopt;
    const QVariantMap props = table->value(u"doc_props"_s).toMap();
    const QVariant lastPage = table->value(u"last_page"_s);
    Sidecar sidecar{.document = table->value(u"partial_md5_checksum"_s).toString(),
                    .format = format.toLower(),
                    .title = props.value(u"title"_s).toString().trimmed(),
                    .authors = {},
                    .progress = table->contains(u"last_xpointer"_s) ? table->value(u"last_xpointer"_s).toString() : placeOf(lastPage),
                    .percentage = std::clamp(table->value(u"percent_finished"_s).toDouble(), 0.0, 1.0),
                    .finished = table->value(u"summary"_s).toMap().value(u"status"_s).toString() == u"complete"_s,
                    .marks = marksOf(*table)};
    for (const QString &author : props.value(u"authors"_s).toString().split(u'\n', Qt::SkipEmptyParts))
        if (!author.trimmed().isEmpty())
            sidecar.authors << author.trimmed();
    return sidecar;
}

QString KoreaderSidecar::formatOf(const QString &fileName) {
    constexpr qsizetype before = 9; // "metadata."
    constexpr qsizetype after = 4;  // ".lua"
    if (fileName.size() <= before + after || !fileName.startsWith(u"metadata."_s) || !fileName.endsWith(u".lua"_s))
        return {};
    return fileName.sliced(before, fileName.size() - before - after).toLower();
}

QStringList KoreaderSidecar::findUnder(const QString &folder) {
    QStringList found;
    QDirIterator files(folder, {u"metadata.*.lua"_s}, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        const QFileInfo file(files.next());
        if (file.dir().dirName().endsWith(u".sdr"_s) && !formatOf(file.fileName()).isEmpty())
            found << file.filePath();
    }
    found.sort();
    return found;
}
