#include "graphdrawing.h"

#include <QPair>

namespace {

using namespace std::chrono_literals;

// A frame's worth between two steps of settling, and how long a step may take of it.
constexpr auto frame = 16ms;
constexpr int stepMilliseconds = 6;
// Up to this many nodes are laid out well before they are first seen.
constexpr int small = 300;
constexpr int firstMilliseconds = 24, firstMillisecondsLarge = 4;

} // namespace

GraphDrawing::GraphDrawing(QObject *parent) : QObject(parent) {
    // The picture settles a few milliseconds at a time between frames.
    m_settle.setInterval(frame);
    connect(&m_settle, &QTimer::timeout, this, [this] {
        const bool more = m_layout.run(stepMilliseconds);
        emit moved();
        if (!more) {
            m_settle.stop();
            emit settlingChanged();
        }
    });
}

void GraphDrawing::layOut(double aspect) {
    const QList<Node> &all = nodes();
    const int count = static_cast<int>(all.size());
    QList<QPointF> known(count);
    QList<bool> placed(count, false);
    QList<bool> ring(count, false);
    QList<bool> fixed(count, false);
    for (int row = 0; row < count; ++row) {
        const Node &node = all.at(row);
        known[row] = node.at.value_or(QPointF());
        placed[row] = node.at.has_value();
        ring[row] = node.outer;
        fixed[row] = node.fixed;
    }
    QList<QPair<int, int>> pairs;
    pairs.reserve(edges().size());
    for (const Edge &edge : edges())
        pairs.append({edge.from, edge.to});

    const bool wasSettling = settling();
    m_layout.start(count, pairs, known, placed, aspect, ring, fixed);
    if (m_layout.run(count <= small ? firstMilliseconds : firstMillisecondsLarge))
        m_settle.start();
    else
        m_settle.stop();
    if (wasSettling != settling())
        emit settlingChanged();
}

void GraphDrawing::settleNow() {
    m_layout.settle();
    if (m_settle.isActive()) {
        m_settle.stop();
        emit settlingChanged();
    }
    emit moved();
}
