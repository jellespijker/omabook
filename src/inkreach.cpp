#include "inkreach.h"

#include <algorithm>

namespace {

// Whether a point of `from` lies on `item`, its edges included, as the QML
// masks this replaces measured it.
bool onItem(const QQuickItem &from, QPointF point, const QQuickItem &item) {
    const QPointF at = from.mapToItem(&item, point);
    return at.x() >= 0 && at.y() >= 0 && at.x() <= item.width() && at.y() <= item.height();
}

// A control shown at a point of `item`, or under it, that takes the pen itself.
bool takesPen(const QQuickItem &item, QPointF at) {
    if (!item.isVisible() || !item.isEnabled()) {
        return false;
    }
    if (item.property("takesPen").toBool() && at.x() >= 0 && at.y() >= 0 && at.x() <= item.width() && at.y() <= item.height()) {
        return true;
    }
    const QList<QQuickItem *> children = item.childItems();
    return std::ranges::any_of(children, [&item, at](const QQuickItem *child) { return takesPen(*child, item.mapToItem(child, at)); });
}

} // namespace

void InkReach::setBounded(bool bounded) {
    if (m_bounded != bounded) {
        m_bounded = bounded;
        emit changed();
    }
}

void InkReach::set(QPointer<QQuickItem> &slot, QQuickItem *item) {
    if (slot != item) {
        slot = item;
        emit changed();
    }
}

bool InkReach::contains(const QPointF &point) const {
    if (m_surface.isNull()) {
        return false;
    }
    const QQuickItem &surface = *m_surface;
    if (m_bounded && !onItem(surface, point, surface)) {
        return false;
    }
    if ((m_shownIn && !onItem(surface, point, *m_shownIn)) || (m_within && !onItem(surface, point, *m_within))) {
        return false;
    }
    if (m_covering && m_covering->isVisible() && onItem(surface, point, *m_covering)) {
        return false;
    }
    return !(m_yieldTo && takesPen(*m_yieldTo, surface.mapToItem(m_yieldTo, point)));
}
