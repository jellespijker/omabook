#pragma once

#include <QImage>
#include <QList>
#include <QPointF>
#include <optional>
#include <vector>

// Which frames of a video panned along a shelf a scan takes (#387), told the
// frames one by one in their order. A frame a hand moved while it was taken
// is smeared, and print on a spine is then lost; two frames a moment apart
// show the same spines, and reading both costs a model twice for nothing. So
// the pan is cut into stretches along which the camera moved a third of a
// frame, and of each stretch the sharpest frame is taken: two taken are never
// more than about two thirds of a frame apart, so that every spine is whole
// in one, and the scan gives each spine seen in two once (ScanDecision).
// How sharp a frame is, is the variance of its Laplacian; how far the camera
// moved, is where the light down its columns (or along its rows) of one frame
// matches the next's best. Only these measures are kept, never the frames.
class FrameChoice {
public:
    // How far along the camera moves in one stretch, in a frame's width (or height).
    static constexpr double stretch = 1.0 / 3;
    // How wide a frame is measured, in pixels: enough for the print on a
    // spine to count, small enough to be quick. A wider one is made smaller.
    static constexpr int measuredWidth = 480;

    // The next frame of the video.
    void add(const QImage &frame);
    // The frames taken, by their place in the order they were added.
    [[nodiscard]] QList<qsizetype> chosen() const;

    // How sharp the frame is: the variance of the Laplacian of its grey.
    [[nodiscard]] static double sharpness(const QImage &frame);
    // How far the camera moved from `from` to `to`: what `to` shows at a
    // place, `from` showed that far to the right (x) and down (y), in the
    // frames' width and height.
    [[nodiscard]] static QPointF moved(const QImage &from, const QImage &to);

private:
    // The light of a frame, made small, down its columns and along its rows.
    struct Light {
        std::vector<double> columns;
        std::vector<double> rows;
    };
    [[nodiscard]] static Light lightOf(const QImage &grey);
    [[nodiscard]] static QPointF moved(const Light &from, const Light &to);

    // The sharpest frame of the stretch so far.
    struct Best {
        qsizetype frame = 0;
        double sharpness = 0;
    };

    std::optional<Light> m_last;
    qsizetype m_frames = 0;
    double m_travelled = 0; // how far the camera moved since the first frame, in frames
    qsizetype m_stretch = 0;
    std::optional<Best> m_best;
    QList<qsizetype> m_chosen;
};
