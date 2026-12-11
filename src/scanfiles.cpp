#include "scanfiles.h"

#include <utility>

#include "videoframes.h"

std::expected<ScanFiles::Pictures, Failure> ScanFiles::admit(const QStringList &files) {
    Pictures pictures;
    qsizetype videos = 0;
    for (qsizetype file = 0; file < files.size(); ++file) {
        if (VideoFrames::isVideo(files.at(file))) {
            auto frames = VideoFrames::photos(files.at(file));
            if (!frames)
                return std::unexpected(frames.error());
            ++videos;
            for (ScanPhoto &frame : *frames) {
                pictures.photos.push_back(std::move(frame));
                pictures.files << file;
                pictures.takes << videos;
            }
            continue;
        }
        auto photo = ScanPhoto::admit(files.at(file));
        if (!photo)
            return std::unexpected(photo.error());
        pictures.photos.push_back(std::move(*photo));
        pictures.files << file;
        pictures.takes << 0;
    }
    return pictures;
}
