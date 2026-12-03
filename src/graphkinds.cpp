#include "graphkinds.h"

#include <QHash>
#include <QPainter>
#include <QStringList>
#include <algorithm>

#include "shelfkit/quick/graphcanvas.h"

namespace {

// A path from a few letters: M, L, H, V, C and Z as in SVG, all absolute,
// and O for a whole circle (its middle and its radius).
[[nodiscard]] QPainterPath drawn(const char *text) {
    QPainterPath path;
    const QStringList words = QString::fromLatin1(text).split(' ', Qt::SkipEmptyParts);
    qsizetype at = 0;
    const auto number = [&] { return at < words.size() ? words.at(at++).toDouble() : 0.0; };
    const auto point = [&] {
        const double x = number();
        return QPointF(x, number());
    };
    while (at < words.size()) {
        const QChar letter = words.at(at++).at(0);
        if (letter == 'M') {
            path.moveTo(point());
        } else if (letter == 'L') {
            path.lineTo(point());
        } else if (letter == 'H') {
            path.lineTo(number(), path.currentPosition().y());
        } else if (letter == 'V') {
            path.lineTo(path.currentPosition().x(), number());
        } else if (letter == 'C') {
            const QPointF first = point();
            const QPointF second = point();
            path.cubicTo(first, second, point());
        } else if (letter == 'O') {
            const QPointF middle = point();
            const double radius = number();
            path.addEllipse(middle, radius, radius);
        } else if (letter == 'Z') {
            path.closeSubpath();
        }
    }
    return path;
}

} // namespace

namespace GraphKinds {

QString colorKey(const QString &kind) {
    // People in blue and magenta, the world in green, yellow and cyan, the
    // plot in red, what was asked in orange; the library's own in the
    // window's ink, so the story stands out from the shelf it is on.
    static const QHash<QString, QString> keys{{"character", "blue"}, {"group", "magenta"},   {"place", "green"},     {"item", "yellow"},
                                              {"concept", "cyan"},   {"event", "red"},       {"thread", "red"},      {"theme", "magenta"},
                                              {"topic", "cyan"},     {"question", "orange"}, {"book", "foreground"}, {"author", "muted"},
                                              {"series", "muted"},   {"tag", "muted"}};
    return keys.value(kind, "muted");
}

QColor color(const QString &kind, const QVariantMap &colors, const QColor &foreground, const QColor &background) {
    return shelfkit::GraphPaint::color(colorKey(kind), colors, foreground, background);
}

const QPainterPath &glyph(const QString &kind) {
    static const QHash<QString, QPainterPath> glyphs{
        {"character", drawn("O 12 8 3.6 M 5 20 C 5 15.5 8 13.5 12 13.5 C 16 13.5 19 15.5 19 20")},
        {"group", drawn("O 8.5 9 3 O 16.5 10 2.6 M 3 20 C 3 16 5.5 14.5 8.5 14.5 C 11.5 14.5 14 16 14 20 M 16.5 15 C 19 15 21 16.5 21 20")},
        {"place", drawn("M 12 21 C 8 16 6 13 6 10 C 6 6.5 8.7 4 12 4 C 15.3 4 18 6.5 18 10 C 18 13 16 16 12 21 Z O 12 10 2")},
        {"item", drawn("M 7 4.5 H 17 L 21 10 L 12 20.5 L 3 10 Z M 3 10 H 21")},
        {"concept", drawn("M 12 3 L 14 10 L 21 12 L 14 14 L 12 21 L 10 14 L 3 12 L 10 10 Z")},
        {"event", drawn("M 6 21 V 4 M 6 5 H 18 L 15 9 L 18 13 H 6")},
        {"thread", drawn("M 3 9 C 6 5 9 5 12 9 C 15 13 18 13 21 9 M 3 16 C 6 12 9 12 12 16 C 15 20 18 20 21 16")},
        {"theme", drawn("O 9 12 5.5 O 15 12 5.5")},
        {"topic", drawn("O 12 12 8.5 M 3.5 12 H 20.5 M 12 3.5 C 8 7 8 17 12 20.5 M 12 3.5 C 16 7 16 17 12 20.5")},
        {"question", drawn("M 8 9 C 8 6 10 4.5 12 4.5 C 14.5 4.5 16 6 16 8.5 C 16 11.5 12 11.5 12 15 M 12 19.2 V 19.4")},
        {"book", drawn("M 5 5 H 19 V 19 H 5 Z M 9 5 V 19")},
        {"author", drawn("M 4 20 L 5.5 14.5 L 16 4 L 20 8 L 9.5 18.5 Z M 13.5 6.5 L 17.5 10.5")},
        {"series", drawn("M 4 16.5 H 20 V 20 H 4 Z M 6 11.5 H 19 V 15 H 6 Z M 5 6.5 H 18 V 10 H 5 Z")},
        {"tag", drawn("M 4 4 H 12 L 20 12 L 12 20 L 4 12 Z O 8.5 8.5 1.1")}};
    static const QPainterPath other = drawn("O 12 12 3");
    const auto found = glyphs.constFind(kind);
    return found == glyphs.constEnd() ? other : *found;
}

} // namespace GraphKinds

GraphMark::GraphMark(QQuickItem *parent) : QQuickPaintedItem(parent) {
    setAntialiasing(true);
    setImplicitSize(18, 18);
}

void GraphMark::setKind(const QString &kind) {
    if (kind == m_kind)
        return;
    m_kind = kind;
    emit changed();
    update();
}

void GraphMark::setColors(const QVariantMap &colors) {
    if (colors == m_colors)
        return;
    m_colors = colors;
    emit changed();
    update();
}

void GraphMark::setForeground(const QColor &color) {
    if (color == m_foreground)
        return;
    m_foreground = color;
    emit changed();
    update();
}

void GraphMark::setBackground(const QColor &color) {
    if (color == m_background)
        return;
    m_background = color;
    emit changed();
    update();
}

void GraphMark::paint(QPainter *painter) {
    painter->setRenderHint(QPainter::Antialiasing);
    const QColor fill = GraphKinds::color(m_kind, m_colors, m_foreground, m_background);
    const bool darkTheme = shelfkit::GraphPaint::luminance(m_background) < shelfkit::GraphPaint::luminance(m_foreground);
    shelfkit::GraphPaint::disc(
        painter, QPointF(width() / 2, height() / 2), std::min(width(), height()) / 2 - 0.5, GraphKinds::glyph(m_kind), fill,
        shelfkit::GraphPaint::inkOn(fill, darkTheme ? m_background : m_foreground, darkTheme ? m_foreground : m_background));
}
