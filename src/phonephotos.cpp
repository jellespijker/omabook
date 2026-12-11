#include "phonephotos.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace {

// The folder is the hub's user's alone, as the rest of its state is.
[[nodiscard]] bool madeOwn(const QString &folder) {
    return QDir().mkpath(folder) && QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

[[nodiscard]] bool writeWhole(const QString &path, const QByteArray &bytes) {
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

} // namespace

QString PhonePhotos::listFile() const { return QDir(m_folder).filePath(u"waiting.json"_s); }

QList<PhonePhotos::Waiting> PhonePhotos::waiting() const {
    QFile file(listFile());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QList<Waiting> waiting;
    for (const QJsonValue &one : QJsonDocument::fromJson(file.readAll()).array()) {
        const QString name = one["file"_L1].toString();
        // Only a file of the folder's own: nothing the list says reaches outside it.
        if (!name.isEmpty() && !name.contains(u'/') && !name.startsWith(u'.'))
            waiting << Waiting{.file = name, .spot = one["spot"_L1].toString()};
    }
    return waiting;
}

bool PhonePhotos::write(const QList<Waiting> &waiting) const {
    QJsonArray list;
    for (const Waiting &one : waiting)
        list << QJsonObject{{"file", one.file}, {"spot", one.spot}};
    return writeWhole(listFile(), QJsonDocument(list).toJson(QJsonDocument::Compact));
}

std::expected<qsizetype, Failure> PhonePhotos::keep(const ScanPhoto &photo, const QString &spot) {
    QList<Waiting> waiting = this->waiting();
    if (waiting.size() >= most)
        return std::unexpected(Failure(Failure::Code::HubPhoneFull, {QString::number(most)}));
    const QString name = QUuid::createUuid().toString(QUuid::WithoutBraces) + u".jpg"_s;
    if (!madeOwn(m_folder) || !writeWhole(QDir(m_folder).filePath(name), photo.jpeg()))
        return std::unexpected(Failure(Failure::Code::HubPhoneUnkept, {QDir(m_folder).filePath(name)}));
    waiting << Waiting{.file = name, .spot = spot};
    if (!write(waiting)) {
        QFile::remove(QDir(m_folder).filePath(name));
        return std::unexpected(Failure(Failure::Code::HubPhoneUnkept, {listFile()}));
    }
    return waiting.size();
}

std::expected<std::vector<ScanPhoto>, Failure> PhonePhotos::photos(const QList<Waiting> &which) const {
    std::vector<ScanPhoto> photos;
    for (const Waiting &one : which) {
        auto photo = ScanPhoto::admit(QDir(m_folder).filePath(one.file));
        if (!photo)
            return std::unexpected(photo.error());
        photos.push_back(std::move(*photo));
    }
    return photos;
}

void PhonePhotos::forget(const QList<Waiting> &which) {
    QList<Waiting> waiting = this->waiting();
    for (const Waiting &one : which)
        waiting.removeAll(one);
    // The list first: one that can't be written keeps them all waiting, each with its file.
    if (!(waiting.isEmpty() ? QFile::remove(listFile()) : write(waiting)))
        return;
    for (const Waiting &one : which)
        QFile::remove(QDir(m_folder).filePath(one.file));
}
