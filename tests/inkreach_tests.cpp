// Where an ink surface takes the pen, the mouse and a finger (#360): its
// containment mask, InkReach, asked as Qt asks it, through the surface's
// contains(). On its own surface, in its view, not under what lies over the
// page, and never on a control that takes the pen itself; answered the same
// after the engine has collected its garbage, with nothing said.

#include <QDir>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QtTest>

#include <memory>

#include "inkreach.h"
#include "inksurface.h"

using namespace Qt::StringLiterals;

namespace {

// A page 400 wide in a view 300 wide; a bar over its top, a button that
// takes the pen at its foot, and the surface reaching 50 past the page's right.
constexpr const char *page = R"(import QtQuick
import Omabook

Item {
    width: 600
    height: 400
    Item {
        id: view
        objectName: "view"
        width: 300
        height: 400
        Item {
            id: column
            objectName: "column"
            width: 200
            height: 400
        }
        InkSurface {
            id: ink
            objectName: "ink"
            width: 250
            height: 300
            containmentMask: InkReach {
                objectName: "reach"
                surface: ink
                shownIn: view
                covering: bar
                yieldTo: view
            }
        }
        Rectangle {
            id: bar
            objectName: "bar"
            width: 300
            height: 40
        }
        Item {
            objectName: "button"
            y: 250
            width: 60
            height: 40
            readonly property bool takesPen: true
        }
    }
}
)";

} // namespace

class InkReachTests : public QObject {
    Q_OBJECT

    QQmlEngine m_engine;
    std::unique_ptr<QObject> m_root;
    QStringList m_warnings;

    QQuickItem *item(const QString &name) const { return m_root->findChild<QQuickItem *>(name); }
    InkSurface *surface() const { return m_root->findChild<InkSurface *>(u"ink"_s); }
    InkReach *reach() const { return m_root->findChild<InkReach *>(u"reach"_s); }

private slots:
    void initTestCase() {
        registerInkTypes();
        connect(&m_engine, &QQmlEngine::warnings, this, [this](const QList<QQmlError> &errors) {
            for (const QQmlError &error : errors)
                m_warnings << error.toString();
        });
    }

    void init() {
        m_warnings.clear();
        QQmlComponent component(&m_engine);
        component.setData(page, QUrl::fromLocalFile(QDir::temp().filePath(u"InkReachPage.qml"_s)));
        m_root.reset(component.create());
        QVERIFY2(m_root, qPrintable(component.errorString() + QString::number(component.status())));
        QVERIFY(surface() && reach());
        QCOMPARE(surface()->property("containmentMask").value<QObject *>(), reach());
    }
    void cleanup() { m_root.reset(); }

    void aPointOnThePageIsInReach() {
        QVERIFY(surface()->contains({100, 100}));
        QVERIFY(surface()->contains({0, 41}));
    }

    void notOffTheSurfaceUnlessItReachesPastIt() {
        QVERIFY(!surface()->contains({100, 350}));
        QVERIFY(!surface()->contains({-1, 100}));
        reach()->setBounded(false);
        QVERIFY(surface()->contains({100, 350}));
    }

    void notBeyondTheView() {
        reach()->setBounded(false);
        QVERIFY(surface()->contains({290, 100}));
        QVERIFY(!surface()->contains({310, 100}));
        QVERIFY(!surface()->contains({100, 410}));
    }

    void notOutsideWhatShows() {
        reach()->setWithin(item(u"column"_s));
        QVERIFY(surface()->contains({190, 100}));
        QVERIFY(!surface()->contains({220, 100}));
    }

    void notUnderTheBarWhileItShows() {
        QVERIFY(!surface()->contains({100, 20}));
        item(u"bar"_s)->setVisible(false);
        QVERIFY(surface()->contains({100, 20}));
    }

    void notOnAControlThatTakesThePen() {
        QQuickItem *button = item(u"button"_s);
        QVERIFY(!surface()->contains({30, 270}));
        QVERIFY(surface()->contains({90, 270}));
        button->setEnabled(false);
        QVERIFY(surface()->contains({30, 270}));
        button->setEnabled(true);
        button->setVisible(false);
        QVERIFY(surface()->contains({30, 270}));
        reach()->setYieldTo(nullptr);
        button->setVisible(true);
        QVERIFY(surface()->contains({30, 270}));
    }

    void nothingWithoutItsSurface() {
        reach()->setSurface(nullptr);
        QVERIFY(!surface()->contains({100, 100}));
    }

    // A mask written as a QML function was asked through its compiled
    // form, and now and then Qt found that gone and said so (#360).
    void theSameAfterTheGarbageIsCollected() {
        for (int round = 0; round < 3; ++round) {
            m_engine.collectGarbage();
            QCoreApplication::processEvents();
            QVERIFY(surface()->contains({100, 100}));
            QVERIFY(!surface()->contains({100, 20}));
        }
        QVERIFY2(m_warnings.isEmpty(), qPrintable(m_warnings.join('\n')));
    }
};

QTEST_MAIN(InkReachTests)
#include "inkreach_tests.moc"
