#pragma once

#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QQuickItem>

// Where an ink surface takes the pen, the mouse and a finger (#360): its
// `containmentMask`, answered in C++. A mask written as a QML function is
// asked through that function's compiled form, which Qt can find gone while
// the item is still on screen (it then says "Exception occurred during
// compilation of function: contains(QPointF)" and the surface takes nothing
// there); this one has no QML function to lose.
//
// A point of `surface` is in reach when it is on the surface (unless
// `bounded` is false: line ink reaches past its column), inside `shownIn`
// (the view it is seen in) and `within` where they are set, not under
// `covering` while that shows, and on
// no control under `yieldTo` that says it takes the pen (`takesPen: true`,
// a note's microphone, #148; or a selection's handle, #140).
class InkReach : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *surface READ surface WRITE setSurface NOTIFY changed)
    Q_PROPERTY(bool bounded READ bounded WRITE setBounded NOTIFY changed)
    Q_PROPERTY(QQuickItem *shownIn READ shownIn WRITE setShownIn NOTIFY changed)
    Q_PROPERTY(QQuickItem *within READ within WRITE setWithin NOTIFY changed)
    Q_PROPERTY(QQuickItem *covering READ covering WRITE setCovering NOTIFY changed)
    Q_PROPERTY(QQuickItem *yieldTo READ yieldTo WRITE setYieldTo NOTIFY changed)

public:
    explicit InkReach(QObject *parent = nullptr) : QObject(parent) {}

    [[nodiscard]] QQuickItem *surface() const { return m_surface; }
    void setSurface(QQuickItem *item) { set(m_surface, item); }
    [[nodiscard]] bool bounded() const { return m_bounded; }
    void setBounded(bool bounded);
    [[nodiscard]] QQuickItem *shownIn() const { return m_shownIn; }
    void setShownIn(QQuickItem *item) { set(m_shownIn, item); }
    [[nodiscard]] QQuickItem *within() const { return m_within; }
    void setWithin(QQuickItem *item) { set(m_within, item); }
    [[nodiscard]] QQuickItem *covering() const { return m_covering; }
    void setCovering(QQuickItem *item) { set(m_covering, item); }
    [[nodiscard]] QQuickItem *yieldTo() const { return m_yieldTo; }
    void setYieldTo(QQuickItem *item) { set(m_yieldTo, item); }

    // What QQuickItem::contains asks, a point in the surface's own pixels.
    Q_INVOKABLE bool contains(const QPointF &point) const;

signals:
    void changed();

private:
    void set(QPointer<QQuickItem> &slot, QQuickItem *item);

    QPointer<QQuickItem> m_surface;
    bool m_bounded = true;
    QPointer<QQuickItem> m_shownIn;
    QPointer<QQuickItem> m_within;
    QPointer<QQuickItem> m_covering;
    QPointer<QQuickItem> m_yieldTo;
};
