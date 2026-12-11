#include "scanphoto.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// How well the picture is written anew: print on a spine stays sharp.
constexpr int quality = 90;

// The picture in `device`, upright and no larger than is kept, or why the one called `name` can't be read.
[[nodiscard]] std::expected<QImage, Failure> readFrom(QIODevice &device, const QString &name) {
    QImageReader reader(&device);
    reader.setDecideFormatFromContent(true);
    // Upright as the camera said it was held: that it was held so is not written on.
    reader.setAutoTransform(true);
    // Made smaller while it is read where the format can, so that a large photo is never held whole.
    const QSize size = reader.size();
    const QSize most(ScanPhoto::longestSide, ScanPhoto::longestSide);
    if (size.isValid() && std::max(size.width(), size.height()) > ScanPhoto::longestSide)
        reader.setScaledSize(size.scaled(most, Qt::KeepAspectRatio));
    QImage picture = reader.read();
    if (picture.isNull())
        return std::unexpected(Failure(Failure::Code::FileUnreadable, {name + ": "_L1 + reader.errorString()}));
    if (std::max(picture.width(), picture.height()) > ScanPhoto::longestSide)
        picture = picture.scaled(most, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return picture;
}

} // namespace

ScanPhoto::ScanPhoto(QImage picture, QByteArray jpeg) : m_picture(std::move(picture)), m_jpeg(std::move(jpeg)) {}

std::expected<ScanPhoto, Failure> ScanPhoto::admit(const QString &file) {
    if (!QFileInfo(file).isFile())
        return std::unexpected(Failure(Failure::Code::NoSuchFile, {file}));
    QFile opened(file);
    if (!opened.open(QIODevice::ReadOnly))
        return std::unexpected(Failure(Failure::Code::FileUnreadable, {QFileInfo(file).fileName() + ": "_L1 + opened.errorString()}));
    return admitted(opened, QFileInfo(file).fileName());
}

std::expected<ScanPhoto, Failure> ScanPhoto::admit(const QByteArray &bytes, const QString &name) {
    QBuffer buffer;
    buffer.setData(bytes);
    if (!buffer.open(QIODevice::ReadOnly))
        return std::unexpected(Failure(Failure::Code::FileUnreadable, {name}));
    return admitted(buffer, name);
}

std::expected<ScanPhoto, Failure> ScanPhoto::admitted(QIODevice &device, const QString &name) {
    const auto read = readFrom(device, name);
    if (!read)
        return std::unexpected(read.error());
    auto photo = admit(*read);
    if (!photo)
        return std::unexpected(Failure(Failure::Code::FileUnreadable, {name}));
    return photo;
}

std::expected<ScanPhoto, Failure> ScanPhoto::admit(const QImage &picture) {
    if (picture.isNull())
        return std::unexpected(Failure(Failure::Code::FileUnreadable, {}));
    const QImage sized = std::max(picture.width(), picture.height()) > longestSide
                             ? picture.scaled(QSize(longestSide, longestSide), Qt::KeepAspectRatio, Qt::SmoothTransformation)
                             : picture;
    // Only the pixels go on, drawn onto a picture that says nothing: what the
    // file said in words beside them (a description, the camera's own notes)
    // stays behind, and what showed through the picture is white.
    QImage pixels(sized.size(), QImage::Format_RGB32);
    pixels.fill(Qt::white);
    QPainter(&pixels).drawImage(0, 0, sized);
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    if (!buffer.open(QIODevice::WriteOnly) || !pixels.save(&buffer, "JPG", quality))
        return std::unexpected(Failure(Failure::Code::FileUnreadable, {}));
    // What a reader is given is what is kept, read back: nothing else of the picture is left to give.
    QImage kept = QImage::fromData(jpeg, "JPG");
    return ScanPhoto(std::move(kept), std::move(jpeg));
}
