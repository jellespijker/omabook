// Style profiles in the window (#176): in a book's details and on an author's
// page in the graph, laid out at every size, in German and right to left.

#include <QJsonDocument>
#include <QQuickItem>
#include <QQuickStyle>
#include <QtTest>

#include "desk.h"
#include "fixtures.h"
#include "graph.h"
#include "library.h"
#include "styledesk.h"
#include "styleprofile.h"

using namespace Qt::StringLiterals;

namespace {

// A model that describes the first two chapters, as it is asked to.
class StyleAi : public AiProvider {
public:
    QString name() const override { return u"Stylist"_s; }
    void ask(const AiRequest &) override {
        QTimer::singleShot(0, this, [this] {
            emit delta(u"{\"chapters\": [{\"section\": 0, \"tension\": 2, \"pace\": \"slow\", \"turn\": \"inciting\", "
                       "\"tone\": [\"melancholy\"], \"voice\": [\"lyrical\"], \"tropes\": [\"stranger\"]}, "
                       "{\"section\": 1, \"tension\": 8, \"pace\": \"slow\", \"turn\": \"none\", "
                       "\"tone\": [\"matter-of-fact\"], \"voice\": [\"analytical\"], \"tropes\": [\"unreliable-narrator\"]}]}"_s);
            emit finished();
        });
    }
    void cancel() override {}
};

// A book of four chapters by an author of a long name, read to its third.
qint64 readBook(Desk &desk) {
    QString text;
    for (int i = 0; i < 12; ++i)
        text += u"<p>He walked along the quay and looked at the water. “We should go,” she said. He knew the tide was "
                "turning, and it was.</p>"_s;
    const QString file = desk.dir.filePath("quay.epub");
    if (!Fixtures::chapteredEpub(file, u"The Quay"_s, {{u"One"_s, text}, {u"Two"_s, text}, {u"Three"_s, text}, {u"Four"_s, text}}))
        return 0;
    Library *library = desk.backend->library();
    const qint64 book = library->add(file).id;
    library->setProgress(book, {.place = {.section = 2, .fraction = 0.0}, .percent = 50, .updated = QDateTime::currentSecsSinceEpoch()});
    desk.backend->reload();
    return book;
}

// Described as StyleAi says, in the longest words there are.
void describeIt(Desk &desk, qint64 book) {
    StyleProfile::keepChapters(*desk.backend->library(), book,
                               {{.end = {.section = 0, .fraction = 1.0},
                                 .tension = 2,
                                 .pace = u"slow"_s,
                                 .turn = u"inciting"_s,
                                 .tone = {u"matter-of-fact"_s, u"melancholy"_s},
                                 .voice = {u"analytical"_s},
                                 .tropes = {u"stranger"_s, u"unreliable-narrator"_s}},
                                {.end = {.section = 1, .fraction = 1.0},
                                 .tension = 8,
                                 .pace = u"breathless"_s,
                                 .turn = u"complication"_s,
                                 .tone = {u"ominous"_s},
                                 .voice = {u"colloquial"_s},
                                 .tropes = {u"enemies-to-allies"_s}}});
}

// Scrolls whatever scrolls an item until the item's top is at the top.
void bringUp(QQuickItem *item) {
    for (QQuickItem *up = item->parentItem(); up; up = up->parentItem())
        if (up->inherits("QQuickFlickable")) {
            auto *content = up->property("contentItem").value<QQuickItem *>();
            const double most = std::max(0.0, up->property("contentHeight").toDouble() - up->height());
            up->setProperty("contentY", std::clamp(item->mapToItem(content, QPointF()).y(), 0.0, most));
            return;
        }
}

} // namespace

class StyleViewTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void aBooksDetailsAndAnAuthorsPageShowIt_data() {
        QTest::addColumn<QByteArray>("language");
        QTest::addColumn<bool>("touch");
        QTest::newRow("English") << QByteArray("en") << false;
        QTest::newRow("German") << QByteArray("de") << false;
        QTest::newRow("German under fingers") << QByteArray("de") << true;
        QTest::newRow("right to left") << QByteArray("ar") << false;
    }
    void aBooksDetailsAndAnAuthorsPageShowIt() {
        QFETCH(QByteArray, language);
        QFETCH(bool, touch);
        Desk desk(language, {}, touch);
        QVERIFY(!stock(desk).isEmpty());
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        const qint64 book = readBook(desk);
        QVERIFY(book > 0);
        describeIt(desk, book);
        QVERIFY(desk.resize(QSize(1400, 900)));
        QMetaObject::invokeMethod(desk.window, "selectOnShelf", Q_ARG(QVariant, book));
        // Measured beside the window, then shown.
        QTRY_VERIFY_WITH_TIMEOUT(StyleProfile::kept(*desk.backend->library(), book), 10000);
        QTRY_VERIFY(desk.shows("styleBars") && desk.shows("styleCurve"));
        QVERIFY(desk.find("styleMeasure"));
        QStringList problems;
        const auto look = [&](const QString &state) {
            desk.settle();
            Survey survey{desk.window, desk.touch, {}};
            survey.walk();
            for (const QString &problem : std::as_const(survey.problems))
                problems << QString("%1x%2 %3: %4").arg(desk.window->width()).arg(desk.window->height()).arg(state, problem);
            desk.shot(QString("style-%1%2-%3-%4x%5")
                          .arg(QString::fromLatin1(language), touch ? "-touch" : "", state)
                          .arg(desk.window->width())
                          .arg(desk.window->height()));
        };
        for (const QSize &size : {QSize(1400, 900), QSize(900, 700), QSize(1180, 480)}) {
            QVERIFY(desk.resize(size));
            if (!desk.shows("detailsStyle"))
                continue;
            bringUp(desk.item("detailsStyle"));
            look("details");
            bringUp(desk.item("styleCurve"));
            look("details-curve");
        }

        // The author's page, in the graph.
        QVERIFY(desk.resize(QSize(1400, 900)));
        Graph graph(*desk.backend->library());
        graph.bookNode(book);
        const qint64 author = graph.named({}, "author", "Ann Author");
        QVERIFY(author > 0);
        desk.call("showGraph", QVariant(0));
        QTRY_VERIFY(desk.shows("libraryGraph"));
        QMetaObject::invokeMethod(desk.find("libraryGraph"), "showThing", Q_ARG(QVariant, author));
        QTRY_VERIFY(desk.shows("graphDetailsStyle"));
        for (const QSize &size : {QSize(1400, 900), QSize(480, 800)}) {
            QVERIFY(desk.resize(size));
            if (!desk.shows("graphDetailsStyle"))
                continue;
            bringUp(desk.item("graphDetailsStyle"));
            look("author");
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // Looking at a book the graph doesn't have shows its style and writes
    // nothing: no thing joins the graph for having been looked at.
    void lookingAtABookAddsNothingToTheGraph() {
        Desk desk("en", {}, false);
        const qint64 book = readBook(desk);
        QVERIFY(book > 0);
        const Library &library = *desk.backend->library();
        StyleDesk styles(
            &*desk.settings, [&desk] { return desk.backend->library(); }, [](QString *) -> std::unique_ptr<AiProvider> { return nullptr; });
        QCOMPARE(styles.book(book).value("state").toString(), u"measuring"_s);
        QTRY_COMPARE_WITH_TIMEOUT(styles.book(book).value("state").toString(), u"ready"_s, 10000);
        QVERIFY(styles.book(book).contains("measures"));
        QVERIFY(!Graph(library).hasBookNode(book));
        QVERIFY(Graph(library).styleFacts(book).isEmpty());
        // Once the graph has the book, it is kept.
        Graph(library).bookNode(book);
        QTRY_VERIFY_WITH_TIMEOUT((styles.book(book), StyleProfile::kept(library, book)), 10000);
    }

    // The button's work: the chapters read are described beside the window.
    void theDeskDescribesWhatWasRead() {
        Desk desk("en", {}, false);
        const qint64 book = readBook(desk);
        QVERIFY(book > 0);
        QVERIFY(StyleProfile::keep(*desk.backend->library(), book).has_value());
        StyleDesk styles(
            &*desk.settings, [&desk] { return desk.backend->library(); },
            [](QString *) -> std::unique_ptr<AiProvider> { return std::make_unique<StyleAi>(); });
        QCOMPARE(styles.book(book).value("state").toString(), u"ready"_s);
        QVERIFY(!styles.book(book).contains("described"));
        styles.describe(book);
        QCOMPARE(styles.describing(), book);
        QTRY_COMPARE_WITH_TIMEOUT(styles.describing(), qint64{0}, 10000);
        QCOMPARE(styles.problem(), QString());
        QCOMPARE(styles.book(book).value("described").toMap().value("chapters").toList().size(), 2);
    }
};

QTEST_MAIN(StyleViewTests)
#include "styleview_tests.moc"
