#include <QImage>
#include <QPainter>
#include <QSignalSpy>
#include <QtTest>

#include "graphcanvas.h"
#include "graphdrawing.h"

namespace {

// A graph that is nobody's: no library, no books, only what a drawing is
// asked for. What the canvas and the layout can do with this, they can do
// for any owner (#383).
class Sketch : public GraphDrawing {
public:
    void show(const QList<Node> &nodes, const QList<Edge> &edges) {
        m_nodes = nodes;
        m_edges = edges;
        m_beside = QList<QList<int>>(nodes.size());
        for (const Edge &edge : edges) {
            m_beside[edge.from] << edge.to;
            m_beside[edge.to] << edge.from;
        }
        layOut(1);
        emit changed();
        emit moved();
    }
    void select(qint64 node) {
        m_selected = node;
        emit selectedChanged();
    }

    const QList<Node> &nodes() const override { return m_nodes; }
    const QList<Edge> &edges() const override { return m_edges; }
    int rowOf(qint64 node) const override {
        const auto found = std::ranges::find(m_nodes, node, &Node::id);
        return found == m_nodes.end() ? -1 : static_cast<int>(found - m_nodes.begin());
    }
    const QList<int> &beside(int row) const override { return m_beside.at(row); }
    qint64 selected() const override { return m_selected; }
    qint64 around() const override { return 0; }
    const QPainterPath &glyph(const QString &) const override { return m_glyph; }

private:
    QList<Node> m_nodes;
    QList<Edge> m_edges;
    QList<QList<int>> m_beside;
    qint64 m_selected = 0;
    QPainterPath m_glyph;
};

GraphDrawing::Node nodeAt(qint64 id, const QString &name, double x, bool fixed) {
    GraphDrawing::Node node;
    node.id = id;
    node.kind = "track";
    node.name = name;
    node.color = "blue";
    node.degree = 1;
    node.at = QPointF(x, 0);
    node.fixed = fixed;
    return node;
}

// Three nodes in a row, a hundred apart, the last an outer one in a color
// the palette hasn't got.
QList<GraphDrawing::Node> threeInARow(bool fixed) {
    QList<GraphDrawing::Node> nodes{nodeAt(1, "One", -100, fixed), nodeAt(2, "Two", 0, fixed), nodeAt(3, "Three", 100, fixed)};
    nodes[1].degree = 2;
    nodes[2].kind = "label";
    nodes[2].color = "green";
    nodes[2].caption = "Elsewhere";
    nodes[2].outer = true;
    return nodes;
}

const QList<GraphDrawing::Edge> chain{{.from = 0, .to = 1, .kind = "follows", .across = false},
                                      {.from = 1, .to = 2, .kind = "is on", .across = true}};

} // namespace

class GraphDrawingTests : public QObject {
    Q_OBJECT

private slots:
    void nodesTheOwnerPlacedAndFixedStayThere() {
        // An owner that places every node itself gets no simulation at all:
        // the places are kept, and nothing settles or moves afterwards.
        Sketch sketch;
        sketch.show(threeInARow(true), chain);
        const QList<QPointF> given{{-100, 0}, {0, 0}, {100, 0}};
        QCOMPARE(sketch.positions(), given);
        QVERIFY(!sketch.settling());
        QSignalSpy moved(&sketch, &GraphDrawing::moved);
        QTest::qWait(60);
        QCOMPARE(moved.count(), 0);
        sketch.settleNow();
        QCOMPARE(sketch.positions(), given);
    }

    void aFixedNodeStaysWhileTheOthersSettle() {
        QList<GraphDrawing::Node> nodes = threeInARow(false);
        nodes[0].fixed = true;
        nodes[1].at.reset();
        nodes[2].at.reset();
        nodes[2].outer = false;
        Sketch sketch;
        sketch.show(nodes, chain);
        sketch.settleNow();
        QVERIFY(!sketch.settling());
        QCOMPARE(sketch.positions().at(0), QPointF(-100, 0));
        // The others were given places of their own, apart from each other.
        QVERIFY(QLineF(sketch.positions().at(1), sketch.positions().at(2)).length() > 12);
        QVERIFY(QLineF(sketch.positions().at(0), sketch.positions().at(1)).length() > 12);
    }

    void theCanvasPointsPansAndZoomsOverAnyDrawing() {
        Sketch sketch;
        sketch.show(threeInARow(true), chain);
        GraphCanvas canvas;
        canvas.setSize(QSizeF(600, 400));
        canvas.setDrawing(&sketch);
        canvas.fit(false);

        // Each node is found where it is drawn, and nothing where none is.
        for (const qint64 node : {1, 2, 3}) {
            const QPointF at = canvas.pointOf(node);
            QVERIFY(QRectF(0, 0, 600, 400).contains(at));
            QCOMPARE(canvas.nodeAt(at.x(), at.y()), node);
        }
        QCOMPARE(canvas.nodeAt(canvas.pointOf(2).x(), 20), 0);
        QCOMPARE(canvas.pointOf(9), QPointF(-1, -1));

        // The places the owner gave are kept to scale: the middle one in the middle.
        QCOMPARE(canvas.pointOf(2).x() - canvas.pointOf(1).x(), canvas.pointOf(3).x() - canvas.pointOf(2).x());
        const QPointF before = canvas.pointOf(2);
        canvas.panBy(30, -10);
        QCOMPARE(canvas.pointOf(2), before + QPointF(30, -10));
        const double zoom = canvas.zoom();
        // About a point, which zooms at once and leaves that point where it is.
        canvas.zoomBy(2, canvas.pointOf(2).x(), canvas.pointOf(2).y());
        QCOMPARE(canvas.zoom(), zoom * 2);
        QCOMPARE(canvas.pointOf(2), before + QPointF(30, -10));
        QCOMPARE(sketch.positions().at(1), QPointF(0, 0));
    }

    void aNodeIsDrawnInTheColorItsOwnerNamed() {
        Sketch sketch;
        sketch.show(threeInARow(true), chain);
        GraphCanvas canvas;
        canvas.setSize(QSizeF(600, 400));
        canvas.setColors({{"blue", QColor("#0000ff")}});
        canvas.setForeground(Qt::white);
        canvas.setBackground(Qt::black);
        canvas.setDrawing(&sketch);
        canvas.fit(false);
        QImage frame(600, 400, QImage::Format_ARGB32_Premultiplied);
        frame.fill(Qt::black);
        {
            QPainter painter(&frame);
            canvas.paint(&painter);
        }
        QCOMPARE(frame.pixelColor(canvas.pointOf(1).toPoint()), QColor("#0000ff"));
        // A name the palette hasn't got is muted: between the two inks, and gray.
        const QColor outer = frame.pixelColor(canvas.pointOf(3).toPoint());
        QCOMPARE(outer.red(), outer.blue());
        QVERIFY(outer.red() > 0 && outer.red() < 255);
    }
};

QTEST_MAIN(GraphDrawingTests)
#include "graphdrawing_tests.moc"
