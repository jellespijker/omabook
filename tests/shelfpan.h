#pragma once

// A shelf the tests of a video draw for themselves (#387): a long row of
// spines, each of its own width and colour with marks of print on it, the
// frames a camera panned along it sees, and a frame blurred.

#include <QImage>
#include <QList>
#include <QPainter>
#include <QRandomGenerator>
#include <QSize>

namespace ShelfPan {

// The shelf, `width` long and `height` tall, the same for every `seed`.
inline QImage shelf(int width, int height, quint32 seed = 387) {
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(QColor(70, 50, 30));
    QPainter painter(&image);
    QRandomGenerator random(seed);
    for (int x = 0; x < width;) {
        const int across = 14 + static_cast<int>(random.bounded(46));
        const QColor colour = QColor::fromHsv(static_cast<int>(random.bounded(360)), 60 + static_cast<int>(random.bounded(160)),
                                              90 + static_cast<int>(random.bounded(150)));
        const int top = (height / 10) + static_cast<int>(random.bounded(height / 5));
        painter.fillRect(x, top, across - 2, height - top - (height / 20), colour);
        // The print down the spine: short dark bars.
        for (int y = top + 8; y < height - (height / 10); y += 10 + static_cast<int>(random.bounded(14)))
            painter.fillRect(x + 3, y, across - 8, 3 + static_cast<int>(random.bounded(3)), colour.darker(250));
        x += across;
    }
    return image;
}

// What a camera sees of `shelf` with the left of its frame at `left`.
inline QImage frame(const QImage &shelf, QSize size, int left) { return shelf.copy(left, 0, size.width(), size.height()); }

// The frame as a hand that moved, or a camera that had not found the shelf
// yet, makes it: made a sixth of its size and back, every edge in it soft.
inline QImage blurred(const QImage &frame) {
    return frame.scaled(frame.size() / 6, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
        .scaled(frame.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

// The frames of a pan along `shelf`, from its left, `step` pixels apart,
// `count` of them, every odd one blurred.
inline QList<QImage> pan(const QImage &shelf, QSize size, int step, int count) {
    QList<QImage> frames;
    for (int at = 0; at < count; ++at) {
        const QImage seen = frame(shelf, size, at * step);
        frames << (at % 2 == 1 ? blurred(seen) : seen);
    }
    return frames;
}

} // namespace ShelfPan
