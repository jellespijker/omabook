#include "framechoice.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <span>
#include <utility>

namespace {

// A line of the grey picture's pixels.
[[nodiscard]] std::span<const uchar> lineOf(const QImage &grey, int y) {
    return {grey.constScanLine(y), static_cast<std::size_t>(grey.width())};
}

// How far the camera may move from one frame to the next and still be followed, in a frame:
// a frame and the next then share more than half of what they show.
constexpr double farthest = 0.45;

// The frame in grey, no wider than it is measured.
[[nodiscard]] QImage greyOf(const QImage &frame) {
    QImage grey = frame.convertToFormat(QImage::Format_Grayscale8);
    if (grey.width() > FrameChoice::measuredWidth)
        grey = grey.scaledToWidth(FrameChoice::measuredWidth, Qt::SmoothTransformation);
    return grey;
}

[[nodiscard]] double sharpnessOfGrey(const QImage &grey) {
    if (grey.width() < 3 || grey.height() < 3)
        return 0;
    double sum = 0;
    double squares = 0;
    qsizetype count = 0;
    for (int y = 1; y + 1 < grey.height(); ++y) {
        const auto above = lineOf(grey, y - 1);
        const auto line = lineOf(grey, y);
        const auto below = lineOf(grey, y + 1);
        for (std::size_t x = 1; x + 1 < line.size(); ++x) {
            const double laplacian = (4.0 * line[x]) - line[x - 1] - line[x + 1] - above[x] - below[x];
            sum += laplacian;
            squares += laplacian * laplacian;
            ++count;
        }
    }
    const double mean = sum / static_cast<double>(count);
    return (squares / static_cast<double>(count)) - (mean * mean);
}

// The line of light less its mean, so that a frame the camera made lighter or darker matches as well.
[[nodiscard]] std::vector<double> levelled(std::vector<double> line) {
    if (line.empty())
        return line;
    const double mean = std::accumulate(line.cbegin(), line.cend(), 0.0) / static_cast<double>(line.size());
    for (double &value : line)
        value -= mean;
    return line;
}

// How far along a line of light `to` is moved from `from`, in its length: what
// `to` has at a place, `from` has that far on, where the two differ least.
// Of shifts that match alike, the shortest.
[[nodiscard]] double shiftOf(const std::vector<double> &before, const std::vector<double> &after) {
    const auto length = std::ssize(before);
    if (length < 2 || std::ssize(after) != length)
        return 0;
    const std::vector<double> from = levelled(before);
    const std::vector<double> to = levelled(after);
    const auto most = static_cast<std::ptrdiff_t>(static_cast<double>(length) * farthest);
    double least = std::numeric_limits<double>::max();
    std::ptrdiff_t best = 0;
    // 0, 1, -1, 2, -2, …: the shorter first, so that only a closer match wins over it.
    for (std::ptrdiff_t step = 0; step <= 2 * most; ++step) {
        const std::ptrdiff_t shift = (step % 2 == 0) ? -(step / 2) : (step + 1) / 2;
        double apart = 0;
        const std::ptrdiff_t first = std::max<std::ptrdiff_t>(0, -shift);
        const std::ptrdiff_t last = std::min(length, length - shift);
        for (std::ptrdiff_t at = first; at < last; ++at)
            apart += std::abs(from[static_cast<std::size_t>(at + shift)] - to[static_cast<std::size_t>(at)]);
        apart /= static_cast<double>(last - first);
        if (apart < least) {
            least = apart;
            best = shift;
        }
    }
    return static_cast<double>(best) / static_cast<double>(length);
}

} // namespace

FrameChoice::Light FrameChoice::lightOf(const QImage &grey) {
    Light light{.columns = std::vector<double>(static_cast<std::size_t>(grey.width())),
                .rows = std::vector<double>(static_cast<std::size_t>(grey.height()))};
    for (int y = 0; y < grey.height(); ++y) {
        const auto line = lineOf(grey, y);
        for (std::size_t x = 0; x < line.size(); ++x) {
            light.columns[x] += line[x];
            light.rows[static_cast<std::size_t>(y)] += line[x];
        }
    }
    for (double &column : light.columns)
        column /= std::max(1, grey.height());
    for (double &row : light.rows)
        row /= std::max(1, grey.width());
    return light;
}

QPointF FrameChoice::moved(const Light &from, const Light &to) { return {shiftOf(from.columns, to.columns), shiftOf(from.rows, to.rows)}; }

QPointF FrameChoice::moved(const QImage &from, const QImage &to) { return moved(lightOf(greyOf(from)), lightOf(greyOf(to))); }

double FrameChoice::sharpness(const QImage &frame) { return sharpnessOfGrey(greyOf(frame)); }

void FrameChoice::add(const QImage &frame) {
    const QImage grey = greyOf(frame);
    Light light = lightOf(grey);
    if (m_last) {
        const QPointF step = moved(*m_last, light);
        m_travelled += std::max(std::abs(step.x()), std::abs(step.y()));
    }
    m_last = std::move(light);
    // A new stretch: the sharpest of the one before is taken.
    const auto now = static_cast<qsizetype>(m_travelled / stretch);
    if (now != m_stretch && m_best) {
        m_chosen << m_best->frame;
        m_best.reset();
    }
    m_stretch = now;
    if (const double sharp = sharpnessOfGrey(grey); !m_best || sharp > m_best->sharpness)
        m_best = Best{.frame = m_frames, .sharpness = sharp};
    ++m_frames;
}

QList<qsizetype> FrameChoice::chosen() const {
    QList<qsizetype> chosen = m_chosen;
    if (m_best)
        chosen << m_best->frame;
    return chosen;
}
