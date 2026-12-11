#pragma once

#include <QString>
#include <QtGlobal>
#include <expected>
#include <vector>

#include "failure.h"
#include "scanphoto.h"

// A video given to a scan (#387), panned along a cabinet: a source of
// pictures in front of the scan, which reads them as it reads photos. ffmpeg
// decodes it, as it does the recordings it reads (RecordingPieces); a few
// frames a second are looked at, made small, and FrameChoice says which to
// take; only those are decoded again at full size, and each is let in as a
// photo is (ScanPhoto), so that it is kept and read like one, and the rest of
// the video is neither kept nor sent anywhere.
namespace VideoFrames {

// How many frames of each second of the video are looked at.
inline constexpr int perSecond = 5;
// The most frames taken of one video. A scan holds every picture it reads
// at once, a frame of a 1080p video about 8 MB and of a 4K one about 33 MB,
// and shows each to a model that sees pictures five times (the shelves, then
// four tiles): forty is some 330 MB and 200 questions for a 1080p video, and
// a pan of about thirteen frames' widths along a cabinet.
inline constexpr qsizetype mostFrames = 40;

// Whether the file is a video, by its name and its content.
[[nodiscard]] bool isVideo(const QString &file);

// The frames taken of the video, each let in, in their order. Refused when
// there is no ffmpeg to read it with (RecordingNeedsFfmpeg), or ffmpeg can't
// read it, or it has no frame (FileUnreadable), or it would take more than
// mostFrames (VideoTooLong): then before any frame is decoded at full size.
[[nodiscard]] std::expected<std::vector<ScanPhoto>, Failure> photos(const QString &file);

} // namespace VideoFrames
