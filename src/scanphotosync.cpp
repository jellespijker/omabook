#include "scanphotosync.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QList>
#include <QScopeGuard>
#include <QTemporaryDir>

#include "changelogscans.h"
#include "log.h"
#include "scans.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

// A scan's photo as this computer keeps it: where its file is, and what it is
// known by on every computer, the scan's global id and its place in the scan.
struct Kept {
    QString scan;
    qsizetype place = 0; // from 0
    QString file;

    [[nodiscard]] QString key() const { return scan + u'/' + QString::number(place + 1); }
    [[nodiscard]] bool here() const { return QFileInfo::exists(file); }
};

// Every photo of a scan the log knows, by its key.
[[nodiscard]] QHash<QString, Kept> keptPhotos(const Library &library) {
    QHash<QString, Kept> kept;
    for (const Scans::Scan &scan : Scans::all(library)) {
        const QString gid = Spaces::globalId(library, QString(ChangeLogScans::scanEntity), scan.id);
        if (gid.isEmpty())
            continue;
        for (qsizetype place = 0; place < scan.photos.size(); ++place) {
            const Kept photo{.scan = gid, .place = place, .file = scan.photos.at(place).file};
            kept.insert(photo.key(), photo);
        }
    }
    return kept;
}

// Puts `file` where the photo is kept, when it isn't there yet and holds what the log says it does.
[[nodiscard]] bool place(const Library &library, const Kept &photo, const QString &file) {
    if (photo.here())
        return false;
    const QList<ChangeLogScans::Photo> said = ChangeLogScans::photosOf(library, photo.scan);
    if (photo.place >= said.size() || said.at(photo.place).hash.isEmpty() || Library::hashFile(file) != said.at(photo.place).hash)
        return false;
    return QDir().mkpath(QFileInfo(photo.file).absolutePath()) && QFile::copy(file, photo.file);
}

// Sends there the photos it lacks that this side holds, and has it take them.
[[nodiscard]] int send(const Remote &remote, const QList<Kept> &sending) {
    const auto folder = remote.makeFolder();
    if (!folder) {
        qCWarning(lcSync).noquote() << "the photos of scans could not be sent:" << folder.error();
        return 0;
    }
    const auto drop = qScopeGuard([&] { remote.dropFolder(*folder); });
    QJsonArray files;
    for (qsizetype one = 0; one < sending.size(); ++one) {
        const QString target = *folder + u"/%1.jpg"_s.arg(one + 1);
        if (remote.send(sending.at(one).file, target))
            files << QJsonObject{{"photo", sending.at(one).key()}, {"file", target}};
    }
    const auto taken = remote.exchange(QJsonDocument(QJsonObject{{"files", files}}), {u"sync"_s, u"--take-scan-photos"_s});
    if (!taken || taken->value("taken"_L1).toInt() < files.size())
        qCWarning(lcSync).noquote() << "not every photo of a scan was taken by" << remote.host();
    return taken ? taken->value("taken"_L1).toInt() : 0;
}

} // namespace

QJsonObject ScanPhotoSync::survey(const Library &library) {
    QJsonObject held;
    QJsonArray lacking;
    for (const Kept &photo : keptPhotos(library)) {
        if (photo.here())
            held.insert(photo.key(), photo.file);
        else
            lacking << photo.key();
    }
    return {{"held", held}, {"lacking", lacking}};
}

QJsonObject ScanPhotoSync::take(const Library &library, const QJsonObject &request) {
    const QHash<QString, Kept> kept = keptPhotos(library);
    int taken = 0;
    for (const auto &value : request.value("files"_L1).toArray()) {
        const QJsonObject file = value.toObject();
        const auto photo = kept.constFind(file.value("photo"_L1).toString());
        if (photo != kept.cend() && place(library, *photo, file.value("file"_L1).toString()))
            ++taken;
    }
    return {{"taken", taken}};
}

void ScanPhotoSync::exchange(const Library &library, const Remote &remote, SyncSummary &summary) {
    const Remote::Result asked = remote.omabook({u"sync"_s, u"--scan-photos"_s});
    const QJsonObject there = QJsonDocument::fromJson(asked.output).object();
    // An Omabook from before scans travelled, or a hub from before it kept their photos (#416): nothing to carry.
    if (!asked.ok() || there.isEmpty())
        return;
    const QHash<QString, Kept> kept = keptPhotos(library);
    const QJsonObject heldThere = there.value("held"_L1).toObject();
    const QTemporaryDir scratch;
    for (const Kept &photo : kept) {
        if (photo.here() || !heldThere.contains(photo.key()))
            continue;
        const QString local = scratch.filePath(u"photo.jpg"_s);
        if (remote.fetch(heldThere.value(photo.key()).toString(), local) && place(library, photo, local))
            ++summary.scanPhotosTaken;
        else
            qCWarning(lcSync).noquote() << "a photo of a scan did not arrive whole from" << remote.host();
        QFile::remove(local);
    }
    QList<Kept> sending;
    for (const auto &key : there.value("lacking"_L1).toArray())
        if (const auto photo = kept.constFind(key.toString()); photo != kept.cend() && photo->here())
            sending << *photo;
    if (!sending.isEmpty())
        summary.scanPhotosSent += send(remote, sending);
}
