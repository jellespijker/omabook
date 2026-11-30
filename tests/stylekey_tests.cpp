// The key that has a book described (#343): it always answers, starting,
// stopping, or saying why not and what to do, in the shelf and in the reader.

#include <QQuickStyle>
#include <QSignalSpy>
#include <QtTest>

#include "desk.h"
#include "fixtures.h"
#include "library.h"
#include "styledesk.h"
#include "styleprofile.h"

using namespace Qt::StringLiterals;

namespace {

// A model that describes each chapter it is sent.
class DescribingAi : public AiProvider {
public:
    explicit DescribingAi(int &asked) : m_asked(asked) {}
    QString name() const override { return u"Stylist"_s; }
    void ask(const AiRequest &request) override {
        ++m_asked;
        QStringList chapters;
        for (int section = 0; section < 4; ++section)
            if (request.messages.value(0).text.contains(u"<chapter number=\"%1\">"_s.arg(section)))
                chapters << u"{\"section\": %1, \"tension\": 3}"_s.arg(section);
        QTimer::singleShot(0, this, [this, answer = u"{\"chapters\": [%1]}"_s.arg(chapters.join(u','))] {
            emit delta(answer);
            emit finished();
        });
    }
    void cancel() override {}

private:
    int &m_asked; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): the test's, which outlives it
};

// A book of three chapters.
qint64 quay(Desk &desk) {
    const QString text = QString(u"<p>He walked along the quay and looked at the water. “We should go,” she said.</p>"_s).repeated(12);
    const QString file = desk.dir.filePath("quay.epub");
    if (!Fixtures::chapteredEpub(file, u"The Quay"_s, {{u"One"_s, text}, {u"Two"_s, text}, {u"Three"_s, text}}))
        return 0;
    const qint64 book = desk.backend->library()->add(file).id;
    desk.backend->reload();
    return book;
}

void readTo(Desk &desk, qint64 book, int section) {
    desk.backend->library()->setProgress(
        book, {.place = {.section = section, .fraction = 0.0}, .percent = 33.0 * section, .updated = QDateTime::currentSecsSinceEpoch()});
}

} // namespace

class StyleKeyTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void theKeyAlwaysAnswers() {
        Desk desk("en", {}, false);
        desk.settings->setAiCommand("cat");
        desk.settings->setAiProvider("command");
        const qint64 book = quay(desk);
        QVERIFY(book > 0);
        int asked = 0;
        StyleDesk styles(
            &*desk.settings, [&desk] { return desk.backend->library(); },
            [&asked](QString *) -> std::unique_ptr<AiProvider> { return std::make_unique<DescribingAi>(asked); });
        QSignalSpy said(&styles, &StyleDesk::said);
        // What it says to one press, and once the work it began has ended.
        const auto press = [&](qint64 id) {
            said.clear();
            styles.toggle(id, u"Shift+H"_s);
            const bool done = QTest::qWaitFor([&] { return styles.describing() == 0; }, 10000);
            return done && !said.isEmpty() ? said.last().first().toString() : QString();
        };
        QVERIFY2(press(0).contains(u"Select a book"_s), qPrintable(press(0)));
        QVERIFY(press(-3).contains(u"not a book"_s));
        QVERIFY(press(book).contains(u"haven't begun"_s));
        // Begun, with no chapter finished.
        desk.backend->library()->setProgress(
            book, {.place = {.section = 0, .fraction = 0.5}, .percent = 10, .updated = QDateTime::currentSecsSinceEpoch()});
        QVERIFY(press(book).contains(u"haven't finished a chapter"_s));
        QCOMPARE(asked, 0);

        readTo(desk, book, 2);
        said.clear();
        styles.toggle(book, u"Shift+H"_s);
        QVERIFY(said.last().first().toString().contains(u"is describing"_s));
        QCOMPARE(styles.describingTitle(), u"The Quay"_s);
        // Another book meanwhile: which one is at work, and how to stop it.
        said.clear();
        styles.toggle(book + 100, u"Shift+H"_s);
        QVERIFY(said.last().first().toString().contains(u"The Quay"_s));
        QTRY_COMPARE(styles.describing(), qint64{0});
        QVERIFY(said.last().first().toString().contains(u"Described 2 chapters"_s));
        QCOMPARE(asked, 1);

        const QString already = press(book);
        QVERIFY2(already.contains(u"Already described as far as you have read"_s) && already.contains(u"again"_s), qPrintable(already));
        QCOMPARE(asked, 1);
        // The book is measured beside the window before its details offer it.
        QTRY_VERIFY(styles.book(book).value("redescribable").toBool());
        // Pressed again, it describes them anew.
        press(book);
        QCOMPARE(asked, 2);
        // And stops what it began.
        said.clear();
        styles.toggle(book, u"Shift+H"_s);
        QVERIFY(styles.describing() == 0 || styles.describing() == book);
        QTRY_COMPARE(styles.describing(), qint64{0});

        desk.settings->setAiProvider("none");
        QVERIFY(press(book).contains(u"no model for quick work"_s));
    }

    void theKeyWorksOnTheShelfAndInTheReader() {
        Desk desk("en", {}, false);
        desk.settings->setAiCommand("cat");
        desk.settings->setAiProvider("command");
        const qint64 book = quay(desk);
        QVERIFY(book > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1400, 900)));
        QMetaObject::invokeMethod(desk.window, "selectOnShelf", Q_ARG(QVariant, book));
        // On the shelf, for a book not begun: it says so.
        QVERIFY(desk.run("library.style_describe"));
        QVERIFY2(desk.backend->message().contains(u"haven't begun"_s), qPrintable(desk.backend->message()));

        // In the reader, with no details pane to see: said, and shown at work.
        readTo(desk, book, 2);
        desk.backend->dismissMessage();
        desk.reader->openBook(book);
        QTRY_VERIFY(desk.reader->isOpen() && desk.window->property("inReader").toBool());
        QVERIFY(desk.run("library.style_describe"));
        QVERIFY2(desk.backend->message().contains(u"The Quay"_s), qPrintable(desk.backend->message()));
        QVERIFY(desk.window->property("workingUnseen").toString().contains(u"The Quay"_s));
        // The window's stand-in model answers in prose, which is said.
        QTRY_COMPARE(desk.backend->styles()->describing(), qint64{0});
        QVERIFY(!desk.backend->styles()->problem().isEmpty());
        QCOMPARE(desk.backend->message(), desk.backend->styles()->problem());
    }
};

QTEST_MAIN(StyleKeyTests)
#include "stylekey_tests.moc"
