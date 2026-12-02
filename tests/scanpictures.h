#pragma once

// Pictures the tests of a scan make for themselves (#382): a photo with
// things pasted on it, and a JPEG that says where and with what it was taken,
// as a phone's does.

#include <QBuffer>
#include <QImage>
#include <QList>
#include <QPainter>
#include <QtEndian>

namespace ScanPictures {

// A photo's worth of light grey with each picture pasted where it is said to go.
struct Pasted {
    QImage picture;
    QPoint at;
};
inline QImage photo(const QSize &size, const QList<Pasted> &pasted) {
    QImage image(size, QImage::Format_RGB32);
    image.fill(QColor(225, 225, 220));
    QPainter painter(&image);
    for (const Pasted &one : pasted)
        painter.drawImage(one.at, one.picture);
    return image;
}

// What the camera of withCameraDetails() is called.
inline const QByteArray cameraName = "SpyCam 3000";

// The picture as a JPEG file with the details a camera writes into one (an
// Exif block, built here byte by byte): the camera's make, that it was held
// on its side (the picture is to be turned a quarter clockwise to stand
// upright), and where it was taken, 52°22'12" north, 4°53'24" east.
inline QByteArray withCameraDetails(const QImage &picture) {
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    picture.save(&buffer, "JPG", 92);

    QByteArray tiff;
    // Numbers as the block keeps them: the low byte first.
    const auto u16 = [&tiff](quint16 value) {
        tiff.append(static_cast<char>(value & 0xFF));
        tiff.append(static_cast<char>(value >> 8));
    };
    const auto u32 = [&u16](quint32 value) {
        u16(static_cast<quint16>(value & 0xFFFF));
        u16(static_cast<quint16>(value >> 16));
    };
    const auto entry = [&](quint16 tag, quint16 type, quint32 count, quint32 value) {
        u16(tag);
        u16(type);
        u32(count);
        u32(value);
    };
    const QByteArray make = cameraName + '\0';
    constexpr quint32 ifd = 8;
    constexpr quint32 makeAt = ifd + 2 + (3 * 12) + 4;
    const quint32 gpsAt = makeAt + static_cast<quint32>(make.size());
    const quint32 latitudeAt = gpsAt + 2 + (4 * 12) + 4;
    tiff.append("II");
    u16(42);
    u32(ifd);
    u16(3);
    entry(0x010F, 2, static_cast<quint32>(make.size()), makeAt); // Make, as text
    entry(0x0112, 3, 1, 6);                                      // Orientation: turn a quarter clockwise
    entry(0x8825, 4, 1, gpsAt);                                  // where the GPS details are
    u32(0);
    tiff.append(make);
    u16(4);
    entry(0x0001, 2, 2, 'N'); // GPSLatitudeRef
    entry(0x0002, 5, 3, latitudeAt);
    entry(0x0003, 2, 2, 'E'); // GPSLongitudeRef
    entry(0x0004, 5, 3, latitudeAt + 24);
    u32(0);
    for (const quint32 part : {52U, 22U, 12U, 4U, 53U, 24U}) {
        u32(part);
        u32(1);
    }

    // The block's own length, with the two bytes that say it, is the high byte first.
    QByteArray block("\xFF\xE1", 2);
    const qsizetype length = 2 + 6 + tiff.size();
    block.append(static_cast<char>(length >> 8));
    block.append(static_cast<char>(length & 0xFF));
    block.append("Exif\0\0", 6);
    block.append(tiff);
    jpeg.insert(2, block); // right after the marker a JPEG file starts with
    return jpeg;
}

// Whether a JPEG file's bytes say anything of the camera: an Exif block, or
// any block of the kind a camera's details are written in (APP1).
inline bool saysOfCamera(const QByteArray &jpeg) {
    if (jpeg.contains("Exif") || jpeg.contains(cameraName))
        return true;
    // The blocks before the picture itself: each a marker and its length.
    qsizetype at = 2;
    while (at + 4 <= jpeg.size() && static_cast<quint8>(jpeg.at(at)) == 0xFF) {
        const auto marker = static_cast<quint8>(jpeg.at(at + 1));
        if (marker == 0xE1)
            return true;
        if (marker == 0xDA) // the picture starts
            break;
        at += 2 + qFromBigEndian<quint16>(jpeg.constData() + at + 2);
    }
    return false;
}

} // namespace ScanPictures
