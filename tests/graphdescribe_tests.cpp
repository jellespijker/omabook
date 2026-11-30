// Describing how a book is written as part of building its knowledge graph
// (#342, graphdescribe.h): by the same model, never past where the reader is,
// counted in the estimates, retried when it fails, and for books built before
// only when asked (AiUpdate). The models are stand-ins throughout.

#include <QJsonArray>
#include <QJsonObject>
#include <QQuickStyle>
#include <QTemporaryDir>
#include <QtTest>
#include <algorithm>

#include "aiupdate.h"
#include "aiversions.h"
#include "desk.h"
#include "graphbatch.h"
#include "graphbeside.h"
#include "graphbuilt.h"
#include "graphdescribe.h"
#include "graphtools.h"
#include "styledescribe.h"
#include "styleprofile.h"

using namespace Qt::StringLiterals;

namespace {

using AiVersions::Feature;

// A made-up story in three chapters, each with a word of its own, so a test
// can tell which were sent.
[[nodiscard]] QByteArray story() {
    const QByteArray sea = QByteArray("The gulls wheeled over the grey water and the lamp turned through the night. ").repeated(30);
    return "Chapter One\n\nFIRSTMARK.\n\n" + sea + "\n\nChapter Two\n\nSECONDMARK.\n\n" + sea + "\n\nChapter Three\n\nTHIRDMARK.\n\n" + sea
           + "\n";
}

// A model that answers the graph with nothing and describes each chapter it is
// sent, keeping every request.
struct Model {
    QList<AiRequest> asked;
    bool awayForChapters = false; // the call for a description fails
    bool garbled = false;         // a description comes back as prose

    [[nodiscard]] static bool describing(const AiRequest &request) { return request.messages.value(0).text.contains(u"<chapter "_s); }

    [[nodiscard]] QString answer(const AiRequest &request) const {
        if (!describing(request))
            return u"{\"nodes\": [], \"edges\": []}"_s;
        if (garbled)
            return u"What a lovely book."_s;
        QStringList chapters;
        for (int section = 0; section < 3; ++section)
            if (request.messages.value(0).text.contains(u"<chapter number=\"%1\">"_s.arg(section)))
                chapters << u"{\"section\": %1, \"tension\": 3, \"pace\": \"slow\"}"_s.arg(section);
        return u"{\"chapters\": [%1]}"_s.arg(chapters.join(u','));
    }
    GraphBuild::Asker asker() {
        // The signature of GraphBuild::Asker, which it stands in for.
        // ast-grep-ignore: prefer-expected-over-error-out-param
        return [this](const AiRequest &request, QString *reply, QString *error) {
            if (awayForChapters && describing(request)) {
                *error = u"The model is away."_s;
                return false;
            }
            asked << request;
            *reply = answer(request);
            return true;
        };
    }
    [[nodiscard]] int descriptions() const { return static_cast<int>(std::ranges::count_if(asked, describing)); }
    // What was sent to be described, as one text.
    [[nodiscard]] QString described() const {
        QString all;
        for (const AiRequest &request : asked)
            if (describing(request))
                all += request.messages.value(0).text;
        return all;
    }
};

// The same model for the window.
class WindowAi : public AiProvider {
public:
    explicit WindowAi(Model &model) : m_model(model) {}
    QString name() const override { return u"Stand-in"_s; }
    void ask(const AiRequest &request) override {
        const bool away = m_model.awayForChapters && Model::describing(request);
        if (!away)
            m_model.asked << request;
        QTimer::singleShot(0, this, [this, away, answer = m_model.answer(request)] {
            if (away) {
                emit failed(Failure::said(u"The model is away."_s));
                return;
            }
            emit delta(answer);
            emit finished();
        });
    }
    void cancel() override {}

private:
    Model &m_model; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): the test's, which outlives it
};

void readTo(Library &library, qint64 book, const BookPlace &place) {
    const double percent = std::min(100.0, (place.section + place.fraction) * 100 / 3);
    library.setProgress(book, {.place = place, .percent = percent, .updated = QDateTime::currentSecsSinceEpoch()});
}

[[nodiscard]] qint64 addStory(Library &library, const QString &folder) {
    const QString file = folder + u"/The Keeper of Saltmere.txt"_s;
    Fixtures::write(file, story());
    return library.add(file).id;
}

struct Shelf {
    QTemporaryDir dir;
    Library library{dir.filePath(u"Library"_s)};
    qint64 book = 0;
    Model model;

    Shelf() {
        library.open();
        book = addStory(library, dir.path());
    }
    [[nodiscard]] QJsonObject build(bool whole = false) { return GraphOps::build(library, book, {.whole = whole}, model.asker()); }
    [[nodiscard]] QList<int> described() const {
        QList<int> sections = StyleProfile::describedSections(library, book);
        std::ranges::sort(sections);
        return sections;
    }
    [[nodiscard]] bool behind() const {
        const auto all = AiUpdate::behind(library);
        return !all.isEmpty() && all.first().features.contains(Feature::Style);
    }
    // A graph as an Omabook before #342 left it: no word of descriptions.
    void builtBefore(const BookPlace &upTo) { GraphBuild::setBuiltTo(library, book, {book, upTo}); }
};

// The setting switched off for the length of a test.
struct Switched {
    Switched() { Settings().setGraphDescribes(false); }
    ~Switched() { Settings().setGraphDescribes(true); }
    Q_DISABLE_COPY_MOVE(Switched)
};

} // namespace

class GraphDescribeTests : public QObject {
    Q_OBJECT

    QTemporaryDir m_config;

private slots:
    // Settings of the test's own: other suites run beside this one.
    void initTestCase() {
        QQuickStyle::setStyle("Material");
        qputenv("XDG_CONFIG_HOME", m_config.path().toUtf8());
    }

    void theChaptersReadAreDescribedAsTheGraphIsBuilt() {
        Shelf shelf;
        readTo(shelf.library, shelf.book, {.section = 1, .fraction = 0.3});
        const QJsonObject built = shelf.build();
        QVERIFY(!GraphOps::failed(built));
        QCOMPARE(shelf.described(), QList<int>{0});
        QCOMPARE(shelf.model.descriptions(), 1);
        QCOMPARE(built.value("described"_L1).toInt(), 1);
        QCOMPARE(built.value("requests"_L1).toInt(), shelf.model.asked.size());
        QCOMPARE(shelf.model.asked.last().tier, AiRequest::Quick);
        QVERIFY(shelf.model.described().contains(u"FIRSTMARK"_s));
        QVERIFY(!shelf.model.described().contains(u"SECONDMARK"_s));
        // Read on: only what is new.
        readTo(shelf.library, shelf.book, {.section = 2, .fraction = 1.0});
        shelf.model.asked.clear();
        QVERIFY(!GraphOps::failed(shelf.build()));
        QCOMPARE(shelf.described(), (QList<int>{0, 1, 2}));
        QVERIFY(!shelf.model.described().contains(u"FIRSTMARK"_s));
        QVERIFY(!shelf.behind());
    }

    // A graph built whole goes further than the reader; its descriptions don't,
    // and follow as they read.
    void aWholeBuildDescribesNothingPastThePlace() {
        Shelf shelf;
        readTo(shelf.library, shelf.book, {.section = 1, .fraction = 0.3});
        QVERIFY(!GraphOps::failed(shelf.build(true)));
        QCOMPARE(shelf.described(), QList<int>{0});
        QVERIFY(!shelf.model.described().contains(u"SECONDMARK"_s));
        QVERIFY(!shelf.model.described().contains(u"THIRDMARK"_s));
        readTo(shelf.library, shelf.book, {.section = 2, .fraction = 1.0});
        const GraphBatch::Plan plan = GraphBatch::plan(shelf.library, {.books = {shelf.book}});
        QCOMPARE(plan.books, 1);
        shelf.model.asked.clear();
        const GraphBatch::Done done = GraphBatch::run(shelf.library, {.books = {shelf.book}}, shelf.model.asker());
        QCOMPARE(done.requests, plan.requests);
        QCOMPARE(shelf.model.descriptions(), static_cast<int>(shelf.model.asked.size()));
        QCOMPARE(shelf.described(), (QList<int>{0, 1, 2}));

        // One not begun at all has nothing described.
        Shelf unread;
        QVERIFY(!GraphOps::failed(unread.build(true)));
        QCOMPARE(unread.model.descriptions(), 0);
    }

    void theEstimateCountsTheDescriptions() {
        Shelf shelf;
        readTo(shelf.library, shelf.book, {.section = 2, .fraction = 1.0});
        const GraphBatch::Plan plan = GraphBatch::plan(shelf.library, {.books = {shelf.book}});
        const GraphBatch::Plan alone = GraphBatch::plan(shelf.library, {.books = {shelf.book}, .describes = false});
        QCOMPARE(plan.requests, alone.requests + 1);
        QVERIFY(plan.characters > alone.characters);
        const GraphBatch::Done done = GraphBatch::run(shelf.library, {.books = {shelf.book}}, shelf.model.asker());
        QCOMPARE(done.requests, plan.requests);
        QCOMPARE(static_cast<int>(shelf.model.asked.size()), plan.requests);
        QCOMPARE(GraphBatch::plan(shelf.library, {.books = {shelf.book}}).books, 0);
    }

    void aDescriptionThatFailsLeavesTheGraphAndIsTriedAgain_data() {
        QTest::addColumn<bool>("garbled");
        QTest::newRow("the call fails") << false;
        QTest::newRow("the answer can't be read") << true;
    }
    void aDescriptionThatFailsLeavesTheGraphAndIsTriedAgain() {
        QFETCH(const bool, garbled);
        Shelf shelf;
        readTo(shelf.library, shelf.book, {.section = 2, .fraction = 1.0});
        shelf.model.garbled = garbled;
        shelf.model.awayForChapters = !garbled;
        const QJsonObject built = shelf.build();
        QVERIFY(!GraphOps::failed(built));
        QVERIFY(built.value("complete"_L1).toBool());
        QCOMPARE(built.value("problems"_L1).toArray().size(), 1);
        QVERIFY(GraphBuild::builtTo(shelf.library, shelf.book));
        QVERIFY(shelf.described().isEmpty());
        // The next build asks again, and for that alone.
        shelf.model = {};
        QCOMPARE(GraphBatch::plan(shelf.library, {.books = {shelf.book}}).requests, 1);
        QVERIFY(!GraphOps::failed(shelf.build()));
        QCOMPARE(shelf.model.asked.size(), 1);
        QCOMPARE(shelf.described(), (QList<int>{0, 1, 2}));
    }

    void switchedOffTheGraphIsBuiltAlone() {
        Shelf shelf;
        readTo(shelf.library, shelf.book, {.section = 2, .fraction = 1.0});
        {
            const Switched off;
            QVERIFY(!GraphOps::failed(shelf.build()));
            QCOMPARE(shelf.model.descriptions(), 0);
            QVERIFY(!shelf.behind());
        }
        // On again, nothing goes by itself; bringing the book up to date does.
        shelf.model.asked.clear();
        QVERIFY(!GraphOps::failed(shelf.build()));
        QVERIFY(shelf.model.asked.isEmpty());
        QVERIFY(shelf.behind());
        QVERIFY(AiUpdate::run(shelf.library, AiUpdate::plan(shelf.library, {shelf.book}), shelf.model.asker()).problems.isEmpty());
        QCOMPARE(shelf.described(), (QList<int>{0, 1, 2}));
        QVERIFY(!shelf.behind());
    }

    void aBookBuiltBeforeIsDescribedOnlyWhenAsked() {
        Shelf shelf;
        readTo(shelf.library, shelf.book, {.section = 1, .fraction = 1.0});
        shelf.builtBefore({.section = 1, .fraction = 1.0});
        QVERIFY(shelf.behind());
        // Nothing by itself, with nothing new to build...
        QVERIFY(!GraphOps::failed(shelf.build()));
        QVERIFY(shelf.model.asked.isEmpty());
        // ...and with something new, only that.
        readTo(shelf.library, shelf.book, {.section = 2, .fraction = 1.0});
        QVERIFY(!GraphOps::failed(shelf.build()));
        QCOMPARE(shelf.described(), QList<int>{2});
        QVERIFY(!shelf.model.described().contains(u"FIRSTMARK"_s));
        QVERIFY(shelf.behind());
        const AiUpdate::Plan plan = AiUpdate::plan(shelf.library, {shelf.book});
        QCOMPARE(plan.books, 1);
        shelf.model.asked.clear();
        const AiUpdate::Done done = AiUpdate::run(shelf.library, plan, shelf.model.asker());
        QCOMPARE(done.chapters, 2);
        QCOMPARE(static_cast<int>(shelf.model.asked.size()), plan.requests);
        QVERIFY(!shelf.model.described().contains(u"THIRDMARK"_s));
        QCOMPARE(shelf.described(), (QList<int>{0, 1, 2}));
        QVERIFY(!shelf.behind());
    }

    void bringingUpToDateStopsAtThePlace() {
        Shelf shelf;
        shelf.builtBefore({.section = 2, .fraction = 1.0});
        QVERIFY(!shelf.behind()); // not begun
        readTo(shelf.library, shelf.book, {.section = 1, .fraction = 0.3});
        QVERIFY(AiUpdate::run(shelf.library, AiUpdate::plan(shelf.library, {shelf.book}), shelf.model.asker()).problems.isEmpty());
        QCOMPARE(shelf.described(), QList<int>{0});
        QVERIFY(!shelf.model.described().contains(u"SECONDMARK"_s));
        readTo(shelf.library, shelf.book, {.section = 2, .fraction = 1.0});
        QVERIFY(shelf.behind());
    }

    // Every chapter described by hand already: the first estimate finds nothing
    // to send, and the book is listed no more.
    void aBookDescribedByHandIsNotListedAgain() {
        Shelf shelf;
        readTo(shelf.library, shelf.book, {.section = 2, .fraction = 1.0});
        shelf.builtBefore({.section = 2, .fraction = 1.0});
        const GraphBuild::Asker ask = shelf.model.asker();
        const auto asker = [&ask](const AiRequest &request) -> std::expected<QString, Failure> {
            QString answer, why;
            if (!ask(request, &answer, &why))
                return std::unexpected(Failure::said(why));
            return answer;
        };
        QVERIFY(StyleDescribe::describe(shelf.library, shelf.book, false, false, asker).has_value());
        const AiUpdate::Plan plan = AiUpdate::plan(shelf.library, {shelf.book});
        QCOMPARE(plan.books, 0);
        QCOMPARE(plan.requests, 0);
        QVERIFY(!shelf.behind());
    }

    void theWindowDescribesAsTheGraphGrows() {
        Desk desk("en", {}, false);
        Library &library = *desk.backend->library();
        const qint64 book = addStory(library, desk.dir.path());
        desk.backend->reload();
        Model model;
        const auto factory = [&model](QString *) -> std::unique_ptr<AiProvider> { return std::make_unique<WindowAi>(model); };
        Assistant assistant(&*desk.reader, factory);
        assistant.setGraphMode([] { return u"ask"_s; });
        desk.reader->openBook(book);
        QTRY_VERIFY(desk.reader->isOpen());
        desk.reader->setSection(1);
        model.awayForChapters = true;
        assistant.growGraph();
        QTRY_VERIFY(!assistant.graphBusy() && GraphBuild::builtTo(library, book));
        QVERIFY(StyleProfile::describedSections(library, book).isEmpty());
        // Asked again with nothing new read: only what failed.
        model.awayForChapters = false;
        model.asked.clear();
        assistant.growGraph();
        QTRY_VERIFY(!assistant.graphBusy() && !StyleProfile::describedSections(library, book).isEmpty());
        QCOMPARE(StyleProfile::describedSections(library, book), QList<int>{0});
        QCOMPARE(model.asked.size(), 1);
        QVERIFY(!model.described().contains(u"SECONDMARK"_s));
        // A graph a hub built grows no further here, and is described as read.
        GraphBuild::setBuiltTo(library, book, {book, 2, 1.0});
        GraphBuilt::mark(library, book,
                         {.state = GraphBuilt::State::Built,
                          .by = u"homehub"_s,
                          .hub = true,
                          .at = QDateTime::currentDateTime(),
                          .to = BookPlace{2, 1.0}});
        assistant.setGraphMode([] { return u"auto"_s; });
        assistant.setGraphWait(0);
        model.asked.clear();
        desk.reader->setSection(2);
        QTRY_VERIFY(!assistant.graphBusy() && StyleProfile::describedSections(library, book).size() == 2);
        QCOMPARE(model.descriptions(), static_cast<int>(model.asked.size()));
    }

    void theWindowLeavesDescriptionsOutWhenSwitchedOff() {
        const Switched off;
        Desk desk("en", {}, false);
        Library &library = *desk.backend->library();
        const qint64 book = addStory(library, desk.dir.path());
        desk.backend->reload();
        Model model;
        Assistant assistant(&*desk.reader,
                            [&model](QString *) -> std::unique_ptr<AiProvider> { return std::make_unique<WindowAi>(model); });
        assistant.setGraphMode([] { return u"ask"_s; });
        desk.reader->openBook(book);
        QTRY_VERIFY(desk.reader->isOpen());
        desk.reader->setSection(1);
        assistant.growGraph();
        QTRY_VERIFY(!assistant.graphBusy() && GraphBuild::builtTo(library, book));
        QCOMPARE(model.descriptions(), 0);
        const auto record = AiVersions::of(library, book, Feature::Style);
        QVERIFY(record && record->older);
    }
};

QTEST_MAIN(GraphDescribeTests)
#include "graphdescribe_tests.moc"
