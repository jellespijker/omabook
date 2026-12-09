#include "changelogscans.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

#include "changelog.h"
#include "changelogfields.h"
#include "hlc.h"
#include "library.h"
#include "papercopies.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QString compact(const QJsonDocument &document) { return QString::fromUtf8(document.toJson(QJsonDocument::Compact)); }

// What a scan or a finding is called on every computer: made up the first time it is asked for.
[[nodiscard]] QString named(const Library &library, const QString &entity, qint64 id, const QString &prefix) {
    QString gid = Spaces::globalId(library, entity, id);
    if (gid.isEmpty()) {
        gid = prefix + QUuid::createUuid().toString(QUuid::WithoutBraces);
        Spaces::setGlobalId(library, entity, id, gid);
    }
    return gid;
}

// What is said once of a thing: said when the log has nothing of that field yet.
void sayOnce(const Library &library, const ChangeLogFields::Context &context, const QString &field, const QString &value) {
    if (!context.existing.contains(field))
        ChangeLog::append(library, {context.space, context.entity, context.gid, field, value, std::nullopt});
}

[[nodiscard]] ChangeLogFields::Context contextOf(const Library &library, const QString &entity, const QString &gid, bool baseline) {
    return {&library, Spaces::personalSpace(library), entity, gid, ChangeLogFields::logged(library, entity, gid), baseline};
}

// A scan, and its photos, each by the hash of its file: all of it said once,
// so nothing when the log knows it already.
void scanToLog(const Library &library, qint64 id, bool baseline) {
    QSqlQuery row = ChangeLog::query(library, u"SELECT started FROM scans WHERE id = ?"_s, {id});
    if (!row.next())
        return;
    const qint64 started = row.value(0).toLongLong();
    row.finish();
    const ChangeLogFields::Context context =
        contextOf(library, QString(ChangeLogScans::scanEntity), named(library, QString(ChangeLogScans::scanEntity), id, u"s:"_s), baseline);
    if (context.existing.contains(u"started"_s) && context.existing.contains(u"photos"_s))
        return;
    QJsonArray photos;
    for (QSqlQuery photo = ChangeLog::query(
             library, u"SELECT file, width, height, spot FROM scan_photos WHERE scan_id = ? ORDER BY position, id"_s, {id});
         photo.next();) {
        QJsonObject said{{"hash", Library::hashFile(library.root() + '/' + photo.value(0).toString())},
                         {"width", photo.value(1).toInt()},
                         {"height", photo.value(2).toInt()}};
        // Said only of a photo that shows one, so a scan of none is said as before.
        if (const QString spot = photo.value(3).toString(); !spot.isEmpty())
            said.insert("spot", spot);
        photos << said;
    }
    sayOnce(library, context, u"started"_s, QString::number(started));
    sayOnce(library, context, u"photos"_s, compact(QJsonDocument(photos)));
}

// What became of a finding, as its field `state` says it.
[[nodiscard]] QString stateOf(const Library &library, const QString &state, const QString &why, qint64 copy, qint64 same) {
    QJsonObject said{{"state", state}};
    if (!why.isEmpty())
        said.insert("why", why);
    if (copy > 0)
        said.insert("copy", PaperCopies::globalId(library, copy));
    if (same > 0)
        said.insert("same", named(library, QString(ChangeLogScans::findingEntity), same, u"f:"_s));
    return compact(QJsonDocument(said));
}

// A finding: what it is, said once, and what became of it, as it is now.
void findingToLog(const Library &library, qint64 id, bool onlyNew, bool baseline) {
    QSqlQuery row = ChangeLog::query(library,
                                     u"SELECT f.scan_id, p.position, f.area, f.kind, f.read, f.state, f.why, f.copy_id, f.same_id "
                                     "FROM scan_findings AS f JOIN scan_photos AS p ON p.id = f.photo_id WHERE f.id = ?"_s,
                                     {id});
    if (!row.next())
        return;
    const qint64 scan = row.value(0).toLongLong();
    const QStringList kept{row.value(1).toString(), row.value(2).toString(), row.value(3).toString(),
                           row.value(4).toString(), row.value(5).toString(), row.value(6).toString()};
    const qint64 copy = row.value(7).toLongLong();
    const qint64 same = row.value(8).toLongLong();
    row.finish();
    // Its scan first, so the log never speaks of a finding of a scan it doesn't know.
    scanToLog(library, scan, baseline);
    const QString scanGid = Spaces::globalId(library, QString(ChangeLogScans::scanEntity), scan);
    ChangeLogFields::Context context = contextOf(library, QString(ChangeLogScans::findingEntity),
                                                 named(library, QString(ChangeLogScans::findingEntity), id, u"f:"_s), baseline);
    if (onlyNew && !context.existing.isEmpty())
        return;
    sayOnce(library, context, u"scan"_s, scanGid);
    sayOnce(library, context, u"photo"_s, kept.at(0));
    sayOnce(library, context, u"area"_s, kept.at(1));
    sayOnce(library, context, u"kind"_s, kept.at(2));
    sayOnce(library, context, u"read"_s, kept.at(3));
    ChangeLogFields::write(context, u"state"_s, stateOf(library, kept.at(4), kept.at(5), copy, same),
                           Hlc::normalize(Spaces::wallSeconds(library)));
}

[[nodiscard]] QList<qint64> numbersIn(const Library &library, const QString &sql) {
    QList<qint64> numbers;
    for (QSqlQuery row = ChangeLog::query(library, sql); row.next();)
        numbers << row.value(0).toLongLong();
    return numbers;
}

} // namespace

void ChangeLogScans::syncToLog(const Library &library, bool baseline) {
    for (const qint64 scan : numbersIn(library, u"SELECT id FROM scans ORDER BY id"_s))
        scanToLog(library, scan, baseline);
    for (const qint64 finding : numbersIn(library, u"SELECT id FROM scan_findings ORDER BY id"_s))
        findingToLog(library, finding, true, baseline);
}

void ChangeLogScans::syncRowsToLog(const Library &library, const QList<qint64> &scans, const QList<qint64> &findings) {
    for (const qint64 scan : scans)
        scanToLog(library, scan, false);
    for (const qint64 finding : findings)
        findingToLog(library, finding, false, false);
}

QList<ChangeLogScans::Photo> ChangeLogScans::photosOf(const QString &said) {
    QList<Photo> photos;
    for (const auto &value : QJsonDocument::fromJson(said.toUtf8()).array()) {
        const QJsonObject photo = value.toObject();
        photos << Photo{.hash = photo.value("hash"_L1).toString(),
                        .size = QSize(photo.value("width"_L1).toInt(), photo.value("height"_L1).toInt()),
                        .spot = photo.value("spot"_L1).toString()};
    }
    return photos;
}

QList<ChangeLogScans::Photo> ChangeLogScans::photosOf(const Library &library, const QString &scan) {
    return photosOf(ChangeLogFields::logged(library, QString(scanEntity), scan).value(u"photos"_s).value);
}

ChangeLogScans::Settled ChangeLogScans::settledOf(const QString &said) {
    const QJsonObject state = QJsonDocument::fromJson(said.toUtf8()).object();
    return {.state = state.value("state"_L1).toString(),
            .why = state.value("why"_L1).toString(),
            .copy = state.value("copy"_L1).toString(),
            .same = state.value("same"_L1).toString()};
}
