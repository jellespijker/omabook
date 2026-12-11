#pragma once

#include <QList>
#include <QString>
#include <expected>
#include <vector>

#include "failure.h"
#include "scanphoto.h"

// The photos a phone sent to the hub that wait to be read into a scan (#390):
// each kept only as it was let in (ScanPhoto), a JPEG file in a folder of the
// hub's own, with the spot it was said to show, in the order they came, until
// they are read. Photos sent in one request or in many wait together, so a
// cabinet can be taken a shelf at a time and read as one scan; and they
// stay when the hub stops, to be read another day.
class PhonePhotos {
public:
    // One photo that waits: its file in the folder, and the spot it shows (an id; empty for none said).
    struct Waiting {
        QString file;
        QString spot;

        bool operator==(const Waiting &) const = default;
    };

    // The most that wait at once: a phone that sends more is told to have them read first.
    static constexpr qsizetype most = 100;

    explicit PhonePhotos(QString folder) : m_folder(std::move(folder)) {}

    [[nodiscard]] QList<Waiting> waiting() const;
    // Keeps the photo, to wait after the others, showing `spot`; how many wait
    // now. Refused when as many wait as are kept (HubPhoneFull), and when it
    // can't be written (HubPhoneUnkept).
    [[nodiscard]] std::expected<qsizetype, Failure> keep(const ScanPhoto &photo, const QString &spot);
    // Those photos as they were kept, each let in again: what a scan is given.
    [[nodiscard]] std::expected<std::vector<ScanPhoto>, Failure> photos(const QList<Waiting> &which) const;
    // Those wait no more, and their files are gone; any that came since stay.
    void forget(const QList<Waiting> &which);

private:
    [[nodiscard]] QString listFile() const;
    [[nodiscard]] bool write(const QList<Waiting> &waiting) const;

    QString m_folder;
};
