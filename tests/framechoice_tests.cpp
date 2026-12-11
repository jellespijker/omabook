// Which frames of a video a scan takes (#387), asked directly with frames the
// test draws: how sharp a frame is, how far the camera moved between two, and
// which frames are chosen: the sharpest of each stretch of the pan, far
// enough apart that the shelf moved, near enough that they overlap.

#include <QTransform>
#include <QtTest>

#include "framechoice.h"
#include "shelfpan.h"

using namespace Qt::StringLiterals;

namespace {

constexpr QSize frameSize{640, 360};

[[nodiscard]] QList<qsizetype> chosenOf(const QList<QImage> &frames) {
    FrameChoice choice;
    for (const QImage &frame : frames)
        choice.add(frame);
    return choice.chosen();
}

// Whether `moved` is (x, y), give or take a hundredth.
[[nodiscard]] bool near(QPointF moved, double x, double y) { return qAbs(moved.x() - x) < 0.01 && qAbs(moved.y() - y) < 0.01; }

} // namespace

class FrameChoiceTests : public QObject {
    Q_OBJECT

private slots:
    void aSharpFrameIsSharperThanABlurredOne() {
        const QImage sharp = ShelfPan::frame(ShelfPan::shelf(2000, frameSize.height()), frameSize, 300);
        QVERIFY(FrameChoice::sharpness(sharp) > 2 * FrameChoice::sharpness(ShelfPan::blurred(sharp)));
    }

    void howFarTheCameraMovedIsMeasuredInTheFramesWidth() {
        const QImage shelf = ShelfPan::shelf(2000, frameSize.height());
        const auto at = [&shelf](int left) { return ShelfPan::frame(shelf, frameSize, left); };
        const QPointF right = FrameChoice::moved(at(300), at(364));
        QVERIFY2(near(right, 0.1, 0), qPrintable(u"%1, %2"_s.arg(right.x()).arg(right.y())));
        QVERIFY(near(FrameChoice::moved(at(364), at(300)), -0.1, 0));
        QVERIFY(near(FrameChoice::moved(at(300), at(300)), 0, 0));
        // A blurred frame is placed as well.
        QVERIFY(near(FrameChoice::moved(at(300), ShelfPan::blurred(at(364))), 0.1, 0));
        // Down a shelf stood on its end: in the frames' height.
        const QImage tall = shelf.transformed(QTransform().rotate(90));
        const QPointF down = FrameChoice::moved(tall.copy(0, 300, 360, 640), tall.copy(0, 364, 360, 640));
        QVERIFY2(near(down, 0, 0.1), qPrintable(u"%1, %2"_s.arg(down.x()).arg(down.y())));
    }

    void nothingSeenChoosesNothing() { QCOMPARE(FrameChoice().chosen(), QList<qsizetype>{}); }

    void aCameraHeldStillGivesItsSharpestFrame() {
        const QImage seen = ShelfPan::frame(ShelfPan::shelf(2000, frameSize.height()), frameSize, 300);
        QList<QImage> frames(12, ShelfPan::blurred(seen));
        frames[7] = seen;
        QCOMPARE(chosenOf(frames), QList<qsizetype>{7});
    }

    void aPanGivesSharpFramesAlongItThatOverlap() {
        // 73 frames, 32 pixels apart, every odd one blurred: the camera moves 3.6 frames' widths.
        constexpr int step = 32;
        const QList<QImage> frames = ShelfPan::pan(ShelfPan::shelf(3000, frameSize.height()), frameSize, step, 73);
        const QList<qsizetype> chosen = chosenOf(frames);
        QVERIFY2(chosen.size() >= 5 && chosen.size() <= 16, qPrintable(QString::number(chosen.size())));
        for (const qsizetype frame : chosen)
            QVERIFY2(frame % 2 == 0, qPrintable(u"frame %1 is blurred"_s.arg(frame)));
        // From the start of the pan to its end.
        QVERIFY(chosen.first() * step <= frameSize.width() / 2);
        QVERIFY(chosen.last() * step >= (72 * step) - (frameSize.width() / 2));
        // Each moved on from the one before, and overlaps it by a quarter of a frame at least.
        for (qsizetype at = 1; at < chosen.size(); ++at) {
            const qsizetype apart = (chosen.at(at) - chosen.at(at - 1)) * step;
            QVERIFY2(apart > 0 && apart <= frameSize.width() * 3 / 4, qPrintable(u"%1 pixels apart"_s.arg(apart)));
        }
    }
};

QTEST_MAIN(FrameChoiceTests)
#include "framechoice_tests.moc"
