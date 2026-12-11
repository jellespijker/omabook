#include "videoframes.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QList>
#include <QMimeDatabase>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>
#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <utility>

#include "framechoice.h"

using namespace Qt::StringLiterals;

namespace {

// How long ffmpeg may say nothing while it decodes, and how long it may take to write the frames taken.
constexpr int quietAtMost = 60 * 1000;
constexpr int writingAtMost = 30 * 60 * 1000;

[[nodiscard]] Failure unreadable(const QString &file, const QString &why = {}) {
    const QString name = QFileInfo(file).fileName();
    return Failure(Failure::Code::FileUnreadable, {why.isEmpty() ? name : name + u": "_s + why});
}

// Why ffmpeg failed, as it said it, else as the system says.
[[nodiscard]] QString saidBy(QProcess &process) {
    const QString said = QString::fromUtf8(process.readAllStandardError()).trimmed().left(300);
    return said.isEmpty() ? process.errorString() : said;
}

// What ffmpeg is asked of every pass over the video: its pictures alone, the
// same few of each second, so that a frame is the same frame in both.
[[nodiscard]] QStringList decoding(const QString &file, const QString &filters) {
    return {u"-nostdin"_s, u"-hide_banner"_s, u"-nostats"_s, u"-v"_s,  u"error"_s, u"-i"_s,
            file,          u"-an"_s,          u"-sn"_s,      u"-dn"_s, u"-vf"_s,   u"fps=%1,%2"_s.arg(VideoFrames::perSecond).arg(filters)};
}

// A number in a PGM's head, from `at` on, past the white space before it; none while more is to come.
[[nodiscard]] std::optional<int> numberIn(const QByteArray &bytes, qsizetype &at) {
    while (at < bytes.size() && QChar::isSpace(static_cast<uchar>(bytes.at(at))))
        ++at;
    const qsizetype first = at;
    while (at < bytes.size() && QChar::isDigit(static_cast<uchar>(bytes.at(at))))
        ++at;
    if (at >= bytes.size() || at == first)
        return std::nullopt;
    return bytes.sliced(first, at - first).toInt();
}

// The first whole frame in `pending`, taken off it: a grey PGM as ffmpeg
// writes them one after another ("P5", its width, height and largest value,
// one white space, then a byte for every pixel). None while more is to come.
[[nodiscard]] std::optional<QImage> takeFrame(QByteArray &pending) {
    if (pending.size() < 2)
        return std::nullopt;
    // Anything else is not what was asked for, and is passed over.
    if (!pending.startsWith("P5")) {
        pending.clear();
        return std::nullopt;
    }
    qsizetype at = 2;
    std::array<int, 3> head{};
    for (int &number : head) {
        const auto read = numberIn(pending, at);
        if (!read)
            return std::nullopt;
        number = *read;
    }
    const auto [width, height, largest] = head;
    const qsizetype start = at + 1;
    const qsizetype size = qsizetype{width} * height;
    if (largest > 255 || width <= 0 || height <= 0) {
        pending.clear();
        return std::nullopt;
    }
    if (pending.size() < start + size)
        return std::nullopt;
    QImage frame(width, height, QImage::Format_Grayscale8);
    for (int y = 0; y < height; ++y)
        std::ranges::copy(QByteArrayView(pending).sliced(start + (qsizetype{y} * width), width),
                          std::span(frame.scanLine(y), static_cast<std::size_t>(width)).begin());
    pending.remove(0, start + size);
    return frame;
}

// Which frames to take: each looked at small, in grey, as ffmpeg decodes it.
[[nodiscard]] std::expected<QList<qsizetype>, Failure> chosenOf(const QString &ffmpeg, const QString &file) {
    QProcess process;
    process.start(ffmpeg, decoding(file, u"scale=%1:-2,format=gray"_s.arg(FrameChoice::measuredWidth))
                              + QStringList{u"-f"_s, u"image2pipe"_s, u"-c:v"_s, u"pgm"_s, u"-"_s});
    if (!process.waitForStarted())
        return std::unexpected(unreadable(file, process.errorString()));
    FrameChoice choice;
    QByteArray pending;
    const auto look = [&] {
        pending += process.readAllStandardOutput();
        while (const auto frame = takeFrame(pending))
            choice.add(*frame);
    };
    while (process.state() != QProcess::NotRunning) {
        if (!process.waitForReadyRead(quietAtMost) && process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished();
            return std::unexpected(unreadable(file, saidBy(process)));
        }
        look();
    }
    look();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return std::unexpected(unreadable(file, saidBy(process)));
    QList<qsizetype> chosen = choice.chosen();
    if (chosen.isEmpty())
        return std::unexpected(unreadable(file));
    return chosen;
}

// The frames taken, decoded again at full size into `folder`, each let in.
[[nodiscard]] std::expected<std::vector<ScanPhoto>, Failure> taken(const QString &ffmpeg, const QString &file,
                                                                   const QList<qsizetype> &chosen, const QTemporaryDir &folder) {
    QStringList which;
    for (const qsizetype frame : chosen)
        which << u"eq(n,%1)"_s.arg(frame);
    QProcess process;
    // Each frame selected is written as it is, and none is repeated to fill the time between them.
    process.start(ffmpeg, decoding(file, u"select='%1'"_s.arg(which.join(u'+')))
                              + QStringList{u"-fps_mode"_s, u"passthrough"_s, folder.filePath(u"frame-%05d.png"_s)});
    if (!process.waitForStarted() || !process.waitForFinished(writingAtMost) || process.exitStatus() != QProcess::NormalExit
        || process.exitCode() != 0)
        return std::unexpected(unreadable(file, saidBy(process)));
    const QStringList frames = QDir(folder.path()).entryList({u"frame-*.png"_s}, QDir::Files, QDir::Name);
    if (frames.isEmpty())
        return std::unexpected(unreadable(file));
    std::vector<ScanPhoto> photos;
    for (const QString &frame : frames) {
        auto photo = ScanPhoto::admit(folder.filePath(frame));
        if (!photo)
            return std::unexpected(photo.error());
        photos.push_back(std::move(*photo));
    }
    return photos;
}

} // namespace

bool VideoFrames::isVideo(const QString &file) { return QMimeDatabase().mimeTypeForFile(file).name().startsWith("video/"_L1); }

std::expected<std::vector<ScanPhoto>, Failure> VideoFrames::photos(const QString &file) {
    if (!QFileInfo(file).isFile())
        return std::unexpected(Failure(Failure::Code::NoSuchFile, {file}));
    const QString ffmpeg = QStandardPaths::findExecutable(u"ffmpeg"_s);
    if (ffmpeg.isEmpty())
        return std::unexpected(Failure(Failure::Code::RecordingNeedsFfmpeg, {QFileInfo(file).fileName()}));
    const auto chosen = chosenOf(ffmpeg, file);
    if (!chosen)
        return std::unexpected(chosen.error());
    if (chosen->size() > mostFrames)
        return std::unexpected(Failure(Failure::Code::VideoTooLong,
                                       {QFileInfo(file).fileName(), QString::number(chosen->size()), QString::number(mostFrames)}));
    // The frames are written here only to be let in, and go when it does.
    const QTemporaryDir folder;
    if (!folder.isValid())
        return std::unexpected(unreadable(file, folder.errorString()));
    return taken(ffmpeg, file, *chosen, folder);
}
