#include "scans.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSqlQuery>
#include <QVariant>
#include <algorithm>
#include <array>
#include <utility>
#include <variant>

#include "bookplace.h"
#include "changelog.h"
#include "changelogscans.h"
#include "library.h"
#include "papercopies.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

using Scans::Finding;

// What a finding's state and the reason it waits are called where they are kept and shown.
struct StateName {
    Finding::State state;
    QLatin1StringView name;
};
constexpr std::array stateNames{StateName{Finding::State::Added, "added"_L1}, StateName{Finding::State::Waiting, "waiting"_L1},
                                StateName{Finding::State::Dismissed, "dismissed"_L1}, StateName{Finding::State::Seen, "seen"_L1},
                                StateName{Finding::State::Same, "same"_L1}};
struct WhyName {
    Finding::Why why;
    QLatin1StringView name;
};
constexpr std::array whyNames{WhyName{Finding::Why::None, ""_L1},
                              WhyName{Finding::Why::Unknown, "unknown"_L1},
                              WhyName{Finding::Why::NotLookedUp, "not_looked_up"_L1},
                              WhyName{Finding::Why::Several, "several"_L1},
                              WhyName{Finding::Why::Moved, "moved"_L1},
                              WhyName{Finding::Why::Unread, "unread"_L1},
                              WhyName{Finding::Why::Partly, "partly_read"_L1}};

[[nodiscard]] QString nameOf(Finding::State state) { return std::ranges::find(stateNames, state, &StateName::state)->name; }
[[nodiscard]] QString nameOf(Finding::Why why) { return std::ranges::find(whyNames, why, &WhyName::why)->name; }
// What is kept as something this Omabook has no name for waits, for no reason it can give.
[[nodiscard]] Finding::State stateNamed(QStringView name) {
    const auto *const found = std::ranges::find_if(stateNames, [name](const StateName &one) { return one.name == name; });
    return found == stateNames.end() ? Finding::State::Waiting : found->state;
}
[[nodiscard]] Finding::Why whyNamed(QStringView name) {
    const auto *const found = std::ranges::find_if(whyNames, [name](const WhyName &one) { return one.name == name; });
    return found == whyNames.end() ? Finding::Why::None : found->why;
}

// What was read, back from how it is kept: its kind's name and readJson().
[[nodiscard]] Scans::Read readOf(const QString &kind, const QString &kept) {
    const QJsonObject read = QJsonDocument::fromJson(kept.toUtf8()).object();
    if (kind == "spine"_L1)
        return Scans::SpineRead{.title = read.value("title"_L1).toString(),
                                .author = read.value("author"_L1).toString(),
                                .partly = read.value("partly"_L1).toBool(),
                                .catalog = read.value("catalog"_L1).toBool()};
    // A kind this Omabook does not know reads as a barcode without an ISBN.
    return Scans::BarcodeRead{.isbn = read.value("isbn"_L1).toString()};
}

// Where a scan's photos are kept, under the library's folder: one folder for each scan.
[[nodiscard]] QString keptAt(qint64 scan, int position) { return u".scans/%1/%2.jpg"_s.arg(scan).arg(position); }

[[nodiscard]] Failure unwritable(const QString &why = {}) { return Failure(Failure::Code::LibraryUnwritable, {why}); }

// A scan or a finding written here, for the log to say so to one's other
// computers (ChangeLogScans): marked as the triggers mark a book's row.
void sayWritten(const Library &library, const QString &entity, qint64 id) {
    ChangeLog::exec(library, u"INSERT OR IGNORE INTO log_dirty VALUES (?, ?)"_s, {entity, id});
}

// Writes the photo's file, and its row once the file is there.
[[nodiscard]] std::expected<Scans::Photo, Failure> keep(const Library &library, qint64 scan, int position, const ScanPhoto &photo,
                                                        const QString &spot) {
    const QString kept = keptAt(scan, position);
    const QString file = library.root() + '/' + kept;
    QSaveFile target(file);
    if (!QDir().mkpath(QFileInfo(file).absolutePath()) || !target.open(QIODevice::WriteOnly) || target.write(photo.jpeg()) < 0
        || !target.commit())
        return std::unexpected(unwritable(target.errorString()));
    const QSize size = photo.picture().size();
    const auto id =
        ChangeLog::insert(library, u"INSERT INTO scan_photos (scan_id, position, file, width, height, spot) VALUES (?, ?, ?, ?, ?, ?)"_s,
                          {scan, position, kept, size.width(), size.height(), spot});
    if (!id)
        return std::unexpected(unwritable(id.error()));
    return Scans::Photo{.id = *id, .scan = scan, .file = file, .size = size, .spot = spot};
}

[[nodiscard]] QList<Scans::Photo> photosOf(const Library &library, qint64 scan) {
    QList<Scans::Photo> photos;
    for (QSqlQuery row = ChangeLog::query(
             library, u"SELECT id, file, width, height, spot FROM scan_photos WHERE scan_id = ? ORDER BY position, id"_s, {scan});
         row.next();)
        photos.append({.id = row.value(0).toLongLong(),
                       .scan = scan,
                       .file = library.root() + '/' + row.value(1).toString(),
                       .size = QSize(row.value(2).toInt(), row.value(3).toInt()),
                       .spot = row.value(4).toString()});
    return photos;
}

// The findings a statement selects: its columns are `findingColumns`.
constexpr QLatin1StringView findingColumns = "id, scan_id, photo_id, area, kind, read, state, copy_id, why, same_id"_L1;
[[nodiscard]] QList<Finding> findingsOf(QSqlQuery row) {
    QList<Finding> findings;
    while (row.next())
        findings.append({.id = row.value(0).toLongLong(),
                         .scan = row.value(1).toLongLong(),
                         .photo = row.value(2).toLongLong(),
                         .area = PageRegion::areaOf(row.value(3).toString()),
                         .read = readOf(row.value(4).toString(), row.value(5).toString()),
                         .state = stateNamed(row.value(6).toString()),
                         .copy = row.value(7).toLongLong(),
                         .why = whyNamed(row.value(8).toString()),
                         .same = row.value(9).toLongLong()});
    return findings;
}

[[nodiscard]] QList<Finding> findingsOf(const Library &library, qint64 scan) {
    return findingsOf(
        ChangeLog::query(library, u"SELECT %1 FROM scan_findings WHERE scan_id = ? ORDER BY id"_s.arg(findingColumns), {scan}));
}

// A finding that waits becomes this: with the copy it made when added, and why when it waits on.
[[nodiscard]] std::expected<Finding, Failure> settled(const Library &library, qint64 id, Finding::State state, qint64 copy,
                                                      Finding::Why why) {
    const Library::Batch batch(library);
    if (!batch.begun())
        return std::unexpected(Failure(Failure::Code::LibraryBusy));
    auto finding = Scans::finding(library, id);
    if (!finding)
        return std::unexpected(Failure(Failure::Code::NoSuchFinding, {QString::number(id)}));
    if (finding->state != Finding::State::Waiting)
        return std::unexpected(Failure(Failure::Code::FindingNotWaiting, {QString::number(id)}));
    if (!ChangeLog::exec(library, u"UPDATE scan_findings SET state = ?, copy_id = ?, why = ? WHERE id = ?"_s,
                         {nameOf(state), copy, nameOf(why), id}))
        return std::unexpected(unwritable());
    sayWritten(library, QString(ChangeLogScans::findingEntity), id);
    finding->state = state;
    finding->copy = copy;
    finding->why = why;
    return *finding;
}

[[nodiscard]] Scans::Scan filled(const Library &library, qint64 id, qint64 started) {
    return {.id = id, .started = started, .photos = photosOf(library, id), .findings = findingsOf(library, id)};
}

} // namespace

QString Scans::kindOf(const Read &read) { return std::holds_alternative<SpineRead>(read) ? u"spine"_s : u"barcode"_s; }

QJsonObject Scans::readJson(const Read &read) {
    if (const auto *const barcode = std::get_if<BarcodeRead>(&read))
        return {{"isbn", barcode->isbn}};
    const auto &spine = std::get<SpineRead>(read);
    QJsonObject said{{"title", spine.title}, {"author", spine.author}};
    // Said only when so, so a spine read whole and added as read is said as little as it is.
    if (spine.partly)
        said.insert("partly", true);
    if (spine.catalog)
        said.insert("catalog", true);
    return said;
}

QString Scans::isbnOf(const Read &read) {
    const auto *const barcode = std::get_if<BarcodeRead>(&read);
    return barcode != nullptr ? barcode->isbn : QString();
}

QJsonObject Scans::Photo::toJson() const {
    return {{"id", id}, {"file", file}, {"width", size.width()}, {"height", size.height()}, {"spot", spot}};
}

QJsonObject Scans::Finding::toJson() const {
    QJsonObject object{{"id", id},
                       {"scan", scan},
                       {"photo", photo},
                       {"region", QJsonObject{{"x", area.x()}, {"y", area.y()}, {"width", area.width()}, {"height", area.height()}}},
                       {"kind", kindOf(read)},
                       {"read", readJson(read)},
                       {"state", nameOf(state)}};
    if (copy > 0)
        object.insert("copy", copy);
    if (state == State::Waiting)
        object.insert("why", nameOf(why));
    if (state == State::Same)
        object.insert("same", same);
    if (const auto *const spine = std::get_if<SpineRead>(&read); spine != nullptr && state == State::Added)
        object.insert("added_as", spine->catalog ? u"catalog"_s : u"read"_s);
    return object;
}

bool Scans::Scan::open() const {
    return std::ranges::any_of(findings, [](const Finding &finding) { return finding.state == Finding::State::Waiting; });
}

QJsonObject Scans::Scan::toJson() const {
    QJsonArray kept;
    for (const Photo &photo : photos)
        kept << photo.toJson();
    QJsonArray seen;
    for (const Finding &finding : findings)
        seen << finding.toJson();
    return {{"id", id}, {"started", started}, {"open", open()}, {"photos", kept}, {"findings", seen}};
}

QStringList Scans::step() {
    // What can be taken again by a library that has it, as every step. A
    // finding's copy is no reference: the copy may be removed and its number stays.
    return {u"CREATE TABLE IF NOT EXISTS scans (id INTEGER PRIMARY KEY AUTOINCREMENT, started INTEGER NOT NULL DEFAULT 0)"_s,
            u"CREATE TABLE IF NOT EXISTS scan_photos (id INTEGER PRIMARY KEY AUTOINCREMENT, "
            "scan_id INTEGER NOT NULL REFERENCES scans(id) ON DELETE CASCADE, position INTEGER NOT NULL DEFAULT 0, "
            "file TEXT NOT NULL DEFAULT '', width INTEGER NOT NULL DEFAULT 0, height INTEGER NOT NULL DEFAULT 0)"_s,
            u"CREATE INDEX IF NOT EXISTS scan_photos_scan ON scan_photos(scan_id)"_s,
            u"CREATE TABLE IF NOT EXISTS scan_findings (id INTEGER PRIMARY KEY AUTOINCREMENT, "
            "scan_id INTEGER NOT NULL REFERENCES scans(id) ON DELETE CASCADE, "
            "photo_id INTEGER NOT NULL REFERENCES scan_photos(id) ON DELETE CASCADE, area TEXT NOT NULL DEFAULT '', "
            "kind TEXT NOT NULL DEFAULT '', read TEXT NOT NULL DEFAULT '', state TEXT NOT NULL DEFAULT 'waiting', "
            "copy_id INTEGER NOT NULL DEFAULT 0, why TEXT NOT NULL DEFAULT '')"_s,
            u"CREATE INDEX IF NOT EXISTS scan_findings_scan ON scan_findings(scan_id)"_s};
}

void Scans::withSpots(const Library &library) {
    const auto add = [&library](const QString &table, const QString &column, const QString &kind) {
        QStringList there;
        for (QSqlQuery row = ChangeLog::query(library, u"SELECT name FROM pragma_table_info('%1')"_s.arg(table)); row.next();)
            there << row.value(0).toString();
        if (!there.isEmpty() && !there.contains(column))
            ChangeLog::exec(library, u"ALTER TABLE %1 ADD COLUMN %2 %3"_s.arg(table, column, kind));
    };
    add(u"scan_photos"_s, u"spot"_s, u"TEXT NOT NULL DEFAULT ''"_s);
    add(u"scan_findings"_s, u"same_id"_s, u"INTEGER NOT NULL DEFAULT 0"_s);
}

std::expected<Scans::Scan, Failure> Scans::start(const Library &library, std::span<const ScanPhoto> photos, const QStringList &spots) {
    const Library::Batch batch(library);
    if (!batch.begun())
        return std::unexpected(Failure(Failure::Code::LibraryBusy));
    Scan scan{.id = 0, .started = Spaces::wallSeconds(library), .photos = {}, .findings = {}};
    const auto id = ChangeLog::insert(library, u"INSERT INTO scans (started) VALUES (?)"_s, {scan.started});
    if (!id)
        return std::unexpected(unwritable(id.error()));
    scan.id = *id;
    for (const ScanPhoto &photo : photos) {
        const auto kept = keep(library, scan.id, static_cast<int>(scan.photos.size()) + 1, photo, spots.value(scan.photos.size()));
        if (!kept) {
            // A scan is kept with all of its photos or not at all.
            ChangeLog::exec(library, u"DELETE FROM scans WHERE id = ?"_s, {scan.id});
            QDir(QFileInfo(library.root() + '/' + keptAt(scan.id, 1)).absolutePath()).removeRecursively();
            return std::unexpected(kept.error());
        }
        scan.photos << *kept;
    }
    sayWritten(library, QString(ChangeLogScans::scanEntity), scan.id);
    return scan;
}

std::expected<Scans::Finding, Failure> Scans::record(const Library &library, Finding finding) {
    const Library::Batch batch(library);
    if (!batch.begun())
        return std::unexpected(Failure(Failure::Code::LibraryBusy));
    const auto id = ChangeLog::insert(
        library,
        u"INSERT INTO scan_findings (scan_id, photo_id, area, kind, read, state, copy_id, why, same_id) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"_s,
        {finding.scan, finding.photo, PageRegion::areaText(finding.area), kindOf(finding.read),
         QString::fromUtf8(QJsonDocument(readJson(finding.read)).toJson(QJsonDocument::Compact)), nameOf(finding.state), finding.copy,
         nameOf(finding.why), finding.same});
    if (!id)
        return std::unexpected(unwritable(id.error()));
    finding.id = *id;
    sayWritten(library, QString(ChangeLogScans::findingEntity), finding.id);
    return finding;
}

QList<Scans::Scan> Scans::all(const Library &library) {
    QList<std::pair<qint64, qint64>> rows;
    for (QSqlQuery row = ChangeLog::query(library, u"SELECT id, started FROM scans ORDER BY id"_s); row.next();)
        rows.emplaceBack(row.value(0).toLongLong(), row.value(1).toLongLong());
    QList<Scan> scans;
    for (const auto &[id, started] : std::as_const(rows))
        scans << filled(library, id, started);
    return scans;
}

std::optional<Scans::Scan> Scans::scan(const Library &library, qint64 id) {
    QSqlQuery row = ChangeLog::query(library, u"SELECT started FROM scans WHERE id = ?"_s, {id});
    if (!row.next())
        return std::nullopt;
    const qint64 started = row.value(0).toLongLong();
    row.finish();
    return filled(library, id, started);
}

std::optional<Scans::Finding> Scans::finding(const Library &library, qint64 id) {
    const QList<Finding> found =
        findingsOf(ChangeLog::query(library, u"SELECT %1 FROM scan_findings WHERE id = ?"_s.arg(findingColumns), {id}));
    return found.isEmpty() ? std::nullopt : std::optional(found.first());
}

std::optional<Scans::Finding> Scans::findingOf(const Library &library, qint64 copy) {
    // The last: a copy is made by one finding, and seen again by a scan of its spot (#399), which shows where it stands now.
    const QList<Finding> found = findingsOf(ChangeLog::query(
        library, u"SELECT %1 FROM scan_findings WHERE copy_id = ? AND state IN (?, ?) ORDER BY id DESC LIMIT 1"_s.arg(findingColumns),
        {copy, nameOf(Finding::State::Added), nameOf(Finding::State::Seen)}));
    return copy > 0 && !found.isEmpty() ? std::optional(found.first()) : std::nullopt;
}

std::optional<Scans::Photo> Scans::photo(const Library &library, qint64 id) {
    QSqlQuery row = ChangeLog::query(library, u"SELECT scan_id, file, width, height, spot FROM scan_photos WHERE id = ?"_s, {id});
    if (!row.next())
        return std::nullopt;
    return Photo{.id = id,
                 .scan = row.value(0).toLongLong(),
                 .file = library.root() + '/' + row.value(1).toString(),
                 .size = QSize(row.value(2).toInt(), row.value(3).toInt()),
                 .spot = row.value(4).toString()};
}

qint64 Scans::bookOf(const Library &library, const Finding &finding) {
    const bool hasCopy = finding.state == Finding::State::Added || finding.state == Finding::State::Seen;
    const auto copy = hasCopy ? PaperCopies::copy(library, finding.copy) : std::nullopt;
    return copy ? copy->book : 0;
}

QList<Scans::Came> Scans::books(const Library &library, const Scan &scan) {
    QList<Came> came;
    for (const Finding &finding : scan.findings) {
        // A copy that was there already did not come from the scan.
        const qint64 book = finding.state == Finding::State::Added ? bookOf(library, finding) : 0;
        if (book == 0)
            continue;
        auto known = std::ranges::find(came, book, &Came::book);
        if (known == came.end())
            known = came.insert(came.end(), Came{.book = book, .copies = {}});
        known->copies << finding.copy;
    }
    return came;
}

std::expected<Scans::Finding, Failure> Scans::added(const Library &library, qint64 finding, qint64 copy) {
    return settled(library, finding, Finding::State::Added, copy, Finding::Why::None);
}

std::expected<Scans::Finding, Failure> Scans::seen(const Library &library, qint64 finding, qint64 copy) {
    return settled(library, finding, Finding::State::Seen, copy, Finding::Why::None);
}

std::expected<Scans::Finding, Failure> Scans::waits(const Library &library, qint64 finding, Finding::Why why, qint64 copy) {
    return settled(library, finding, Finding::State::Waiting, copy, why);
}

std::expected<Scans::Finding, Failure> Scans::dismiss(const Library &library, qint64 finding) {
    return settled(library, finding, Finding::State::Dismissed, 0, Finding::Why::None);
}

std::expected<Scans::Scan, Failure> Scans::close(const Library &library, qint64 scan) {
    const Library::Batch batch(library);
    if (!batch.begun())
        return std::unexpected(Failure(Failure::Code::LibraryBusy));
    const auto open = Scans::scan(library, scan);
    if (!open)
        return std::unexpected(Failure(Failure::Code::NoSuchScan, {QString::number(scan)}));
    for (const Finding &finding : open->findings)
        if (finding.state == Finding::State::Waiting)
            if (const auto dismissed = dismiss(library, finding.id); !dismissed)
                return std::unexpected(dismissed.error());
    const auto closed = Scans::scan(library, scan);
    if (!closed)
        return std::unexpected(Failure(Failure::Code::NoSuchScan, {QString::number(scan)}));
    return *closed;
}

bool Scans::take(const Library &library, const SaidScan &said) {
    const QString entity = QString(ChangeLogScans::scanEntity);
    if (said.id.isEmpty() || Spaces::localId(library, entity, said.id) > 0)
        return false;
    const Library::Batch batch(library);
    const auto id = ChangeLog::insert(library, u"INSERT INTO scans (started) VALUES (?)"_s, {said.started});
    if (!id)
        return false;
    for (qsizetype place = 0; place < said.photos.size(); ++place) {
        const int position = static_cast<int>(place) + 1;
        const SaidPhoto &photo = said.photos.at(place);
        if (!ChangeLog::insert(library,
                               u"INSERT INTO scan_photos (scan_id, position, file, width, height, spot) VALUES (?, ?, ?, ?, ?, ?)"_s,
                               {*id, position, keptAt(*id, position), photo.size.width(), photo.size.height(), photo.spot}))
            return false;
    }
    Spaces::setGlobalId(library, entity, *id, said.id);
    return true;
}

bool Scans::take(const Library &library, const SaidFinding &said) {
    const Library::Batch batch(library);
    QSqlQuery photo =
        ChangeLog::query(library, u"SELECT id FROM scan_photos WHERE scan_id = ? AND position = ?"_s, {said.scan, said.photo});
    if (said.id.isEmpty() || !photo.next())
        return false;
    const qint64 photoId = photo.value(0).toLongLong();
    photo.finish();
    // What this Omabook has no name for waits, as it does when it is read back.
    const QString state = nameOf(stateNamed(said.state));
    const QString entity = QString(ChangeLogScans::findingEntity);
    if (const qint64 here = Spaces::localId(library, entity, said.id); here > 0) {
        const auto kept = finding(library, here);
        if (!kept || (nameOf(kept->state) == state && kept->copy == said.copy && nameOf(kept->why) == said.why && kept->same == said.same))
            return false;
        return ChangeLog::exec(library, u"UPDATE scan_findings SET state = ?, copy_id = ?, why = ?, same_id = ? WHERE id = ?"_s,
                               {state, said.copy, said.why, said.same, here});
    }
    const auto id = ChangeLog::insert(
        library,
        u"INSERT INTO scan_findings (scan_id, photo_id, area, kind, read, state, copy_id, why, same_id) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"_s,
        {said.scan, photoId, said.area, said.kind, said.read, state, said.copy, said.why, said.same});
    if (id)
        Spaces::setGlobalId(library, entity, *id, said.id);
    return id.has_value();
}
