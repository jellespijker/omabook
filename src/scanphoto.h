#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>
#include <expected>

#include "failure.h"

class QIODevice;

// A photo given to a scan, as it is let in (#382): made no larger than a
// reader has a use for and written anew from its pixels alone, so that where
// it was taken (GPS), with which camera and when are gone. There is no other
// way to make one, and what keeps a photo or reads one takes only this: a
// picture that was not let in can be neither kept nor sent anywhere.
class ScanPhoto {
public:
    // The longest side of a photo let in, in pixels: what a phone's camera
    // makes, near enough, since the print on a spine is read at full size.
    static constexpr int longestSide = 4096;

    // The picture in `file`, let in: turned upright as the camera said it was
    // held, made smaller when it is larger than longestSide, and written
    // anew. Refused when there is no such file (NoSuchFile) or it is no
    // picture that can be read (FileUnreadable).
    [[nodiscard]] static std::expected<ScanPhoto, Failure> admit(const QString &file);
    // A picture that comes as pixels, not as a file (a frame of the
    // computer's camera, #388), let in the same way: made smaller when it is
    // larger than longestSide, and written anew. Refused when it is none
    // (FileUnreadable).
    [[nodiscard]] static std::expected<ScanPhoto, Failure> admit(const QImage &picture);
    // The picture in `bytes`, as a phone sends it to the hub (#390), let in
    // the same way, never written anywhere as it came. Refused when it is no
    // picture that can be read (FileUnreadable), which `name` says.
    [[nodiscard]] static std::expected<ScanPhoto, Failure> admit(const QByteArray &bytes, const QString &name);

    // What a reader looks at: the picture exactly as jpeg() holds it.
    [[nodiscard]] const QImage &picture() const noexcept { return m_picture; }
    // What is kept: the picture as a JPEG file's bytes.
    [[nodiscard]] const QByteArray &jpeg() const noexcept { return m_jpeg; }

private:
    ScanPhoto(QImage picture, QByteArray jpeg);
    [[nodiscard]] static std::expected<ScanPhoto, Failure> admitted(QIODevice &device, const QString &name);

    QImage m_picture;
    QByteArray m_jpeg;
};
