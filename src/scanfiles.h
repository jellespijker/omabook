#pragma once

#include <QList>
#include <QStringList>
#include <expected>
#include <vector>

#include "failure.h"
#include "scanphoto.h"

// The files a scan is started with, as the pictures it reads (#387): a photo
// let in as it is (ScanPhoto), a video as the frames taken of it
// (VideoFrames). The command line and the window start a scan of files so.
namespace ScanFiles {

struct Pictures {
    std::vector<ScanPhoto> photos;
    QList<qsizetype> files; // for each photo, the file it is of, by its place among those given
    QList<qsizetype> takes; // for each photo, the take it is a frame of: 1 for the first video's, 2 for the next; 0 for a photo
};

// Every file let in, in their order, before anything is read or written.
// Refused as the first that can't be is (ScanPhoto::admit, VideoFrames::photos).
[[nodiscard]] std::expected<Pictures, Failure> admit(const QStringList &files);

} // namespace ScanFiles
