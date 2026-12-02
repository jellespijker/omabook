#pragma once

#include <QColor>
#include <QPainterPath>
#include <QQuickPaintedItem>
#include <QVariantMap>

// How a kind of thing looks: which of the theme's colors it takes, and the
// small drawing that tells it from the others of that color.
namespace GraphKinds {
// The key in the theme's palette: "blue", "green", ... or "foreground".
QString colorKey(const QString &kind);
// The color itself, in a theme: its palette by name and its two inks. The
// one function every face of a thing is colored by (its disc in the graph,
// its mark on the page, its name in an answer), so it is one color everywhere.
QColor color(const QString &kind, const QVariantMap &colors, const QColor &foreground, const QColor &background);
// The drawing, on a 24 by 24 grid like the app's other icons.
const QPainterPath &glyph(const QString &kind);
} // namespace GraphKinds

// One kind's mark on its own, for the legend, the list and the details.
class GraphMark : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString kind READ kind WRITE setKind NOTIFY changed)
    Q_PROPERTY(QVariantMap colors READ colors WRITE setColors NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground WRITE setForeground NOTIFY changed)
    Q_PROPERTY(QColor background READ background WRITE setBackground NOTIFY changed)

public:
    explicit GraphMark(QQuickItem *parent = nullptr);

    QString kind() const noexcept { return m_kind; }
    void setKind(const QString &kind);
    QVariantMap colors() const noexcept { return m_colors; }
    void setColors(const QVariantMap &colors);
    QColor foreground() const noexcept { return m_foreground; }
    void setForeground(const QColor &color);
    QColor background() const noexcept { return m_background; }
    void setBackground(const QColor &color);

    void paint(QPainter *painter) override;

signals:
    void changed();

private:
    QString m_kind;
    QVariantMap m_colors;
    QColor m_foreground{Qt::white}, m_background{Qt::black};
};
