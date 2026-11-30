// Events of real history dated from Wikidata (#321, historylookup.h): what is
// sent, what comes back, who may say which event it is, and what a reader is
// told. Wikidata is a stand-in on this computer, and the models are stand-ins
// too: nothing leaves the machine.

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>
#include <algorithm>

#include "aiupdate.h"
#include "bookops.h"
#include "chronicle.h"
#include "chronology.h"
#include "chronologybranch.h"
#include "chronologyhistory.h"
#include "fixtures.h"
#include "graph.h"
#include "graphbuilder.h"
#include "graphcontext.h"
#include "historylookup.h"
#include "historyops.h"
#include "httpserver.h"
#include "library.h"
#include "settings.h"
#include "wikidata.h"

using namespace Qt::StringLiterals;

namespace {

using History::State;

[[nodiscard]] QJsonObject timeClaim(const QString &time, int precision, bool julian = false, const QString &rank = u"normal"_s) {
    const QJsonObject value{
        {"time", time},
        {"precision", precision},
        {"calendarmodel", julian ? u"http://www.wikidata.org/entity/Q1985786"_s : u"http://www.wikidata.org/entity/Q1985727"_s}};
    return {{"rank", rank}, {"mainsnak", QJsonObject{{"snaktype", "value"}, {"datavalue", QJsonObject{{"value", value}}}}}};
}

struct Entity {
    QString id, label, description;
    QJsonObject claims;
    QString alias; // matched by this instead of its label
};

[[nodiscard]] Entity at(const QString &id, const QString &label, const QString &description, const QString &time, bool julian = false,
                        const QString &alias = {}) {
    return {id, label, description, {{"P585", QJsonArray{timeClaim(time, 11, julian)}}}, alias};
}

// Wikidata, as far as it is asked: a search by name and the entities it names.
class StandIn {
public:
    StandIn() : m_server([this](const HttpRequest &request) { return answer(request); }) {
        const auto port = m_server.listen(QHostAddress::LocalHost, 0);
        qputenv("OMABOOK_WIKIDATA_API", "http://127.0.0.1:" + QByteArray::number(port.value_or(0)) + "/w/api.php");
        const Entity tours =
            at(u"Q173077"_s, u"Battle of Tours"_s, u"battle of 732"_s, u"+0732-10-10T00:00:00Z"_s, true, u"Battle of Poitiers"_s);
        const Entity poitiers = at(u"Q201692"_s, u"Battle of Poitiers"_s, u"battle of 1356"_s, u"+1356-09-19T00:00:00Z"_s);
        const Entity page{u"Q224900"_s, u"Battle of Poitiers"_s, u"disambiguation page"_s, {}, {}};
        known.insert(u"battle of poitiers"_s, {tours, poitiers, page});
        known.insert(u"battle of hastings"_s,
                     {at(u"Q83224"_s, u"Battle of Hastings"_s, u"battle of 1066"_s, u"+1066-10-14T00:00:00Z"_s, true)});
    }
    ~StandIn() { qunsetenv("OMABOOK_WIKIDATA_API"); }

    QHash<QString, QList<Entity>> known; // by the name searched, in lower case
    QList<QUrlQuery> asked;
    QList<QByteArray> agents; // who each request said it was
    int status = 200;

    // Every value sent, as one text.
    [[nodiscard]] QString sent() const {
        QString all;
        for (const QUrlQuery &query : asked)
            all += query.toString(QUrl::FullyDecoded) + u'\n';
        return all;
    }

private:
    [[nodiscard]] HttpResponse answer(const HttpRequest &request) {
        asked << request.query;
        agents << request.header("User-Agent");
        if (status != 200)
            return HttpResponse::json(status, "{}");
        if (request.query.queryItemValue(u"action"_s) == "wbsearchentities"_L1) {
            const QString term = request.query.queryItemValue(u"search"_s, QUrl::FullyDecoded).toLower();
            QJsonArray results;
            for (const Entity &entity : known.value(term))
                results << QJsonObject{{"id", entity.id},
                                       {"match", QJsonObject{{"type", entity.alias.isEmpty() ? "label" : "alias"},
                                                             {"text", entity.alias.isEmpty() ? entity.label : entity.alias}}}};
            // A near miss, which is no event of that name.
            if (!results.isEmpty())
                results << QJsonObject{{"id", "Q999"}, {"match", QJsonObject{{"type", "label"}, {"text", term + " reenactment"}}}};
            return HttpResponse::json(200, QJsonDocument(QJsonObject{{"search", results}}).toJson());
        }
        QJsonObject entities;
        const QStringList ids = request.query.queryItemValue(u"ids"_s, QUrl::FullyDecoded).split(u'|');
        for (const QList<Entity> &list : std::as_const(known))
            for (const Entity &entity : list)
                if (ids.contains(entity.id)) {
                    const auto text = [](const QString &value) { return QJsonObject{{"en", QJsonObject{{"value", value}}}}; };
                    entities.insert(
                        entity.id,
                        QJsonObject{{"labels", text(entity.label)}, {"descriptions", text(entity.description)}, {"claims", entity.claims}});
                }
        return HttpResponse::json(200, QJsonDocument(QJsonObject{{"entities", entities}}).toJson());
    }

    HttpServer m_server;
};

// A made-up book of two chapters that speaks of battles.
[[nodiscard]] qint64 addBook(Library &library, const QString &folder) {
    const QString file = folder + u"/Battles.txt"_s;
    const QByteArray filler = QByteArray("SECRETPROSE the rain fell on the long road and nobody spoke of it. ").repeated(30);
    Fixtures::write(file, "Chapter One\n\nHis grandfather fought the Battle of Poitiers beside the Black Prince. " + filler
                              + "\n\nChapter Two\n\nOf the Battle of Hastings they sang. " + filler + "\n");
    return library.add(file).id;
}

void readTo(Library &library, qint64 book, const BookPlace &place) {
    library.setProgress(book,
                        {.place = place, .percent = std::min(100.0, (place.section + place.fraction) * 50), .updated = 1'700'000'000});
}

// An event a model named as one of real history while reading.
[[nodiscard]] qint64 named(Library &library, qint64 book, const QString &name, const BookPlace &place = {0, 0.1},
                           const QString &real = {}) {
    Graph graph(library);
    const GraphPlace at{book, place};
    const qint64 event = graph.upsert({}, u"event"_s, name, u"A battle."_s, {}, at);
    History::Note note;
    note.name = real.isEmpty() ? name : real;
    graph.learn(event, History::factKind(), note.written(), GraphMoment{.place = at, .anchor = {}});
    return event;
}

[[nodiscard]] std::optional<History::Note> noteOf(const Library &library, qint64 event) {
    const auto standing = Chronology::historyOf(Graph(library).facts(event), [](const GraphPlace &) { return true; });
    return standing ? std::optional(standing->note) : std::nullopt;
}

// The date the chronology places an event by, as the reader knows it.
[[nodiscard]] std::optional<Chronology::Dated> dateOf(const Library &library, qint64 event) {
    const auto told = Chronology::of(Graph(library), event, GraphContext::readerKnows(library));
    return told ? Chronology::chosen(told->times) : std::nullopt;
}

[[nodiscard]] bool onHistory(const Library &library, qint64 event) {
    const auto told = Chronology::of(Graph(library), event, GraphContext::readerKnows(library));
    return told && std::ranges::any_of(told->timelines, [](const Chronology::Placed &placed) {
               return placed.timeline.data.value("timeline"_L1).toString() == "history"_L1;
           });
}

// A model that chooses `id` for the first event it is asked about.
struct Chooser {
    QString id;
    QList<AiRequest> asked;

    HistoryLookup::Model model() {
        return [this](const AiRequest &request, QString *answer, QString *) {
            asked << request;
            *answer = u"{\"choices\": [{\"event\": 0, \"id\": \"%1\"}]}"_s.arg(id);
            return true;
        };
    }
};

} // namespace

class HistoryLookupTests : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_home;

    // A library with the book read to its end.
    struct Shelf {
        QTemporaryDir dir;
        Library library{dir.filePath(u"library"_s)};
        qint64 book = 0;
        Shelf() {
            if (library.open()) {
                book = addBook(library, dir.path());
                readTo(library, book, {1, 1.0});
            }
        }
        HistoryLookup::Done look(const HistoryLookup::Model &model = {}, const BookPlace &upTo = {1, 1.0}) {
            QString error;
            const auto document = BookOps::open(&library, QString::number(book), &error);
            const HistoryLookup::Passage passage =
                document ? HistoryLookup::within(GraphBuild::passages(*document, std::nullopt, {book, upTo})) : HistoryLookup::Passage{};
            return HistoryLookup::run(library, book, {book, upTo}, {.passage = passage, .model = model, .stop = {}});
        }
    };

private slots:
    void initTestCase() {
        qputenv("HOME", m_home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", m_home.filePath(u"config"_s).toUtf8());
    }
    void init() { Settings().setHistoryLookup(true); }

    void theDateIsReadAsData() {
        const auto entities = [](const QJsonObject &claims, const QString &label = u"Some battle"_s) {
            const QJsonObject text{{"en", QJsonObject{{"value", label}}}};
            return QJsonDocument(QJsonObject{{"entities", QJsonObject{{"Q1", QJsonObject{{"labels", text}, {"claims", claims}}}}}})
                .toJson();
        };
        const auto read = [&](const QJsonObject &claims) {
            return Wikidata::Source::dated(entities(claims), {u"Q1"_s}, u"en"_s).value_or(QList<History::Item>());
        };
        const auto point = [](const QString &time, int precision) { return QJsonObject{{"P585", QJsonArray{timeClaim(time, precision)}}}; };
        // Wikidata writes 31 BC as -31; the chronology counts 1 BC as year 0.
        QCOMPARE(read(point(u"-0031-09-02T00:00:00Z"_s, 11)).value(0).time.on.at->text(), u"-30-09-02"_s);
        QCOMPARE(read(point(u"+1815-06-00T00:00:00Z"_s, 10)).value(0).time.on.at->text(), u"1815-06"_s);
        QCOMPARE(read(point(u"+1815-00-00T00:00:00Z"_s, 9)).value(0).time.on.at->text(), u"1815"_s);
        // A century is no date, nor is another calendar's or nonsense.
        QVERIFY(read(point(u"+0700-00-00T00:00:00Z"_s, 7)).isEmpty());
        QVERIFY(read(point(u"soon"_s, 11)).isEmpty());
        QVERIFY(read({{"P585", QJsonArray{timeClaim(u"+1815-06-18T00:00:00Z"_s, 11, false, u"deprecated"_s)}}}).isEmpty());
        // The preferred statement wins; a start and an end are a span.
        const auto preferred = read({{"P585", QJsonArray{timeClaim(u"+1000-00-00T00:00:00Z"_s, 9),
                                                         timeClaim(u"+1001-00-00T00:00:00Z"_s, 9, false, u"preferred"_s)}}});
        QCOMPARE(preferred.value(0).time.on.at->text(), u"1001"_s);
        const auto span = read({{"P580", QJsonArray{timeClaim(u"+1337-00-00T00:00:00Z"_s, 9)}},
                                {"P582", QJsonArray{timeClaim(u"+1453-00-00T00:00:00Z"_s, 9)}}});
        QCOMPARE(span.value(0).time.on.from->text(), u"1337"_s);
        QCOMPARE(span.value(0).time.on.to->text(), u"1453"_s);
        // Words of others are bounded and plain.
        const auto hostile = Wikidata::Source::dated(
            entities(point(u"+1815-00-00T00:00:00Z"_s, 9), u"A\u202eb\u0007c "_s + QString(4000, u'x')), {u"Q1"_s}, u"en"_s);
        QVERIFY(hostile && hostile->size() == 1);
        QVERIFY(hostile->first().label.size() <= History::mostName);
        QVERIFY(!hostile->first().label.contains(QChar(0x202E)) && !hostile->first().label.contains(QChar(7)));
        QCOMPARE(hostile->first().url(), u"https://www.wikidata.org/wiki/Q1"_s);
        QVERIFY(!History::Item::isId(u"Q1/../x"_s));
        QVERIFY(!Wikidata::Source::dated("<html>", {u"Q1"_s}, u"en"_s));
    }

    void namesAreMatchedAsWritten() {
        QCOMPARE(Wikidata::Source::compared(u"De slag bij Poitiers"_s), Wikidata::Source::compared(u"Slag bij Poitiers"_s));
        const QByteArray answer = R"json({"search": [
 {"id": "Q1", "match": {"type": "label", "text": "Slag bij Poitiers"}},
 {"id": "Q2", "match": {"type": "alias", "text": "slag bij poitiers"}},
 {"id": "Q3", "match": {"type": "label", "text": "Slag bij Poitiers (schilderij)"}},
 {"id": "bad", "match": {"type": "label", "text": "Slag bij Poitiers"}}]})json";
        const auto matches = Wikidata::Source::matching(answer, u"de Slag bij Poitiers"_s);
        QVERIFY(matches);
        QCOMPARE(matches->ids, (QStringList{u"Q1"_s, u"Q2"_s}));
        QVERIFY(!matches->more);
    }

    void oneEventOfTheNameIsPlacedAndOnlyItsNameIsSent() {
        StandIn wikidata;
        Shelf shelf;
        const qint64 event = named(shelf.library, shelf.book, u"The great fight"_s, {1, 0.1}, u"the Battle of Hastings"_s);
        const auto done = shelf.look();
        QCOMPARE(done.dated, 1);
        QCOMPARE(done.requests, 0);
        const auto date = dateOf(shelf.library, event);
        QVERIFY(date && date->looked);
        QCOMPARE(date->time.on.at->text(), u"1066-10-14"_s);
        QCOMPARE(date->looked->id, u"Q83224"_s);
        QVERIFY(date->looked->julian);
        QVERIFY(onHistory(shelf.library, event));
        // The name and its languages, and nothing of the book or the graph's words for it.
        const QString sent = wikidata.sent();
        QVERIFY(sent.contains(u"Battle of Hastings"_s));
        for (const QString &secret : {u"great fight"_s, u"A battle"_s, u"SECRETPROSE"_s, u"Battles"_s, u"sang"_s})
            QVERIFY2(!sent.contains(secret, Qt::CaseInsensitive), qPrintable(secret));
        for (const QUrlQuery &query : std::as_const(wikidata.asked))
            for (const auto &[key, value] : query.queryItems())
                QVERIFY2((QStringList{u"format"_s, u"action"_s, u"type"_s, u"limit"_s, u"language"_s, u"search"_s, u"props"_s,
                                      u"languages"_s, u"ids"_s}
                              .contains(key)),
                         qPrintable(key));
        // It says who asks as Wikimedia's policy wants, and nothing of the person.
        QVERIFY(!wikidata.agents.isEmpty());
        for (const QByteArray &agent : std::as_const(wikidata.agents))
            QCOMPARE(agent, QByteArray("Omabook/" OMABOOK_VERSION " (https://github.com/jellespijker/omabook)"));
        // Looked up once.
        const qsizetype asked = wikidata.asked.size();
        QCOMPARE(shelf.look().looked, 0);
        QCOMPARE(wikidata.asked.size(), asked);
    }

    void namesakesAreAskedAboutUntilItIsClear() {
        StandIn wikidata;
        Shelf shelf;
        const qint64 event = named(shelf.library, shelf.book, u"Battle of Poitiers"_s);
        // No model: the person is asked and nothing is placed.
        auto done = shelf.look();
        QCOMPARE(done.asked, 1);
        QCOMPARE(noteOf(shelf.library, event)->state, State::Asked);
        QCOMPARE(noteOf(shelf.library, event)->candidates.size(), 2); // the disambiguation page has no date
        QVERIFY(!dateOf(shelf.library, event));
        QVERIFY(!onHistory(shelf.library, event));
        QCOMPARE(HistoryOps::waiting(shelf.library).value("waiting"_L1).toArray().size(), 1);
        // The person's word, only among what was found.
        QVERIFY(!HistoryOps::pick(shelf.library, event, u"Q83224"_s));
        QVERIFY(HistoryOps::pick(shelf.library, event, u"Q173077"_s));
        QCOMPARE(dateOf(shelf.library, event)->time.on.at->text(), u"732-10-10"_s);
        QVERIFY(onHistory(shelf.library, event));
        // And taken back: no date, and off real history.
        QTest::qWait(5);
        QVERIFY(HistoryOps::refuse(shelf.library, event));
        QVERIFY(!dateOf(shelf.library, event));
        QVERIFY(!onHistory(shelf.library, event));
        // Changed their mind.
        QTest::qWait(5);
        QVERIFY(HistoryOps::pick(shelf.library, event, u"Q201692"_s));
        QCOMPARE(dateOf(shelf.library, event)->time.on.at->text(), u"1356-09-19"_s);
        QVERIFY(onHistory(shelf.library, event));
    }

    void theModelOnlyChoosesAmongWhatWasFound_data() {
        QTest::addColumn<QString>("chooses");
        QTest::addColumn<QString>("date");
        QTest::newRow("one of them") << u"Q201692"_s << u"1356-09-19"_s;
        QTest::newRow("cannot tell") << QString() << QString();
        QTest::newRow("something else") << u"Q83224"_s << QString();
    }
    void theModelOnlyChoosesAmongWhatWasFound() {
        QFETCH(QString, chooses);
        QFETCH(QString, date);
        StandIn wikidata;
        Shelf shelf;
        const qint64 event = named(shelf.library, shelf.book, u"Battle of Poitiers"_s);
        Chooser chooser{.id = chooses, .asked = {}};
        const auto done = shelf.look(chooser.model());
        QCOMPARE(done.requests, 1);
        QVERIFY(chooser.asked.first().messages.first().text.contains(u"Black Prince"_s));
        const auto found = dateOf(shelf.library, event);
        QCOMPARE(found ? found->time.on.at->text() : QString(), date);
        QCOMPARE(noteOf(shelf.library, event)->state, date.isEmpty() ? State::Asked : State::Found);
        // The passage is the model's to see, never Wikidata's.
        QVERIFY(!wikidata.sent().contains(u"Black Prince"_s));
    }

    void theBooksDateComesFirstAndAContradictionIsShown() {
        StandIn wikidata;
        Shelf shelf;
        Graph graph(shelf.library);
        // The book's year picks its namesake.
        const qint64 told = named(shelf.library, shelf.book, u"Battle of Poitiers"_s);
        QVERIFY(Chronology::setWhen(graph, told, *EventTime::parse(uR"({"calendar": "gregorian", "at": "1356"})"_s),
                                    GraphMoment{.place = {shelf.book, 0, 0.1}, .anchor = {}}));
        // And a book that says otherwise than the one event of the name.
        const qint64 wrong = named(shelf.library, shelf.book, u"Battle of Hastings"_s, {1, 0.1});
        QVERIFY(Chronology::setWhen(graph, wrong, *EventTime::parse(uR"({"calendar": "gregorian", "at": "1067"})"_s),
                                    GraphMoment{.place = {shelf.book, 1, 0.1}, .anchor = {}}));
        QCOMPARE(shelf.look().dated, 2);
        QCOMPARE(noteOf(shelf.library, told)->item->id, u"Q201692"_s);
        QCOMPARE(dateOf(shelf.library, wrong)->time.on.at->text(), u"1067"_s);
        QVERIFY(!dateOf(shelf.library, wrong)->looked);
        const auto chronicle = Chronology::chronicle(
            Chronology::read(shelf.library, GraphContext::readerKnows(shelf.library), Chronology::tenants(shelf.library).first()));
        QList<qint64> contradicted;
        for (const Chronology::Lane &lane : chronicle.lanes)
            for (const Chronology::Contradiction &contradiction : lane.contradictions)
                if (contradiction.kind == Chronology::Contradiction::Kind::Times)
                    contradicted << contradiction.events;
        QVERIFY(contradicted.contains(wrong));
        QVERIFY(!contradicted.contains(told));
        // What is put in by hand wins over both.
        QVERIFY(Chronology::setWhen(graph, wrong, *EventTime::parse(uR"({"calendar": "gregorian", "at": "1100"})"_s)));
        QCOMPARE(dateOf(shelf.library, wrong)->time.on.at->text(), u"1100"_s);
    }

    void nothingPastTheReaderIsLookedUpOrTold() {
        StandIn wikidata;
        Shelf shelf;
        const qint64 event = named(shelf.library, shelf.book, u"Battle of Hastings"_s, {1, 0.1});
        QCOMPARE(shelf.look({}, {0, 1.0}).looked, 0);
        QVERIFY(wikidata.asked.isEmpty());
        QCOMPARE(shelf.look().dated, 1);
        // A reader who goes back is told nothing of it.
        readTo(shelf.library, shelf.book, {0, 0.5});
        QVERIFY(!Chronology::of(Graph(shelf.library), event, [&](const GraphPlace &at) { return at.notAfter({shelf.book, 0, 0.5}); }));
    }

    void inventedEventsAndAlternateHistoryAreLeftAlone() {
        StandIn wikidata;
        Shelf shelf;
        Graph graph(shelf.library);
        // A date on the story's own calendar.
        const qint64 own = named(shelf.library, shelf.book, u"Battle of Hastings"_s);
        QVERIFY(Chronology::setWhen(graph, own, *EventTime::parse(uR"({"calendar": "Third Age", "at": "3019"})"_s),
                                    GraphMoment{.place = {shelf.book, 0, 0.1}, .anchor = {}}));
        QCOMPARE(shelf.look().looked, 0);
        // A book that departs from real history.
        const qint64 other = named(shelf.library, shelf.book, u"Battle of Poitiers"_s);
        const qint64 history = Chronology::timeline(graph, Chronology::Whose::History, {});
        QVERIFY(Chronology::branch(graph, {.timeline = 0,
                                           .name = u"Another way"_s,
                                           .from = history,
                                           .at = other,
                                           .revealed = GraphMoment{.place = {shelf.book, 1, 0.5}, .anchor = {}},
                                           .proposed = true}));
        QVERIFY(HistoryLookup::departs(graph, shelf.book));
        QCOMPARE(shelf.look().looked, 0);
        QVERIFY(wikidata.asked.isEmpty());
        // Asked about by the person, nothing is placed until they say.
        QVERIFY(HistoryOps::lookUp(shelf.library, other, {}));
        QCOMPARE(noteOf(shelf.library, other)->state, State::Asked);
        QVERIFY(!onHistory(shelf.library, other));
    }

    void itCanBeSwitchedOff() {
        StandIn wikidata;
        Shelf shelf;
        const qint64 event = named(shelf.library, shelf.book, u"Battle of Hastings"_s);
        Settings().setHistoryLookup(false);
        QCOMPARE(shelf.look().looked, 0);
        QVERIFY(!HistoryOps::lookUp(shelf.library, event, {}));
        QVERIFY(!HistoryOps::lookUpBook(shelf.library, shelf.book, {}));
        QVERIFY(wikidata.asked.isEmpty());
    }

    void aSourceThatFailsIsAskedAgainAnotherTime() {
        StandIn wikidata;
        Shelf shelf;
        const qint64 event = named(shelf.library, shelf.book, u"Battle of Hastings"_s);
        wikidata.status = 429;
        const auto done = shelf.look();
        QCOMPARE(done.problems.size(), 1);
        QCOMPARE(noteOf(shelf.library, event)->state, State::Named);
        wikidata.status = 200;
        QCOMPARE(shelf.look().dated, 1);
    }

    void aBuildNamesRealEventsAndDatesThem() {
        StandIn wikidata;
        Shelf shelf;
        QString error;
        const auto document = BookOps::open(&shelf.library, QString::number(shelf.book), &error);
        QVERIFY(document);
        const GraphBuild::Asker ask = [](const AiRequest &, QString *answer, QString *) {
            *answer = uR"({"nodes": [
 {"kind": "event", "name": "The singing battle", "summary": "Sung of.", "section": 1, "real": "Battle of Hastings"},
 {"kind": "event", "name": "The war of the lamps", "summary": "Invented.", "section": 1}], "edges": []})"_s;
            return true;
        };
        const auto built = GraphBuild::build(shelf.library, *document, shelf.book, {shelf.book, 1, 1.0}, ask);
        QCOMPARE(built.times.dated, 1);
        const qint64 event = Graph(shelf.library).named({}, u"event"_s, u"The singing battle"_s);
        QCOMPARE(dateOf(shelf.library, event)->time.on.at->text(), u"1066-10-14"_s);
        QVERIFY(!wikidata.sent().contains(u"lamps"_s));
    }

    // A chronology made before (#318): its events are asked about again, dated
    // ones too, for what really happened, and those looked up.
    void aBookBuiltBeforeIsBroughtUpToDate() {
        StandIn wikidata;
        Shelf shelf;
        Graph graph(shelf.library);
        const GraphPlace place{shelf.book, 1, 0.1};
        const qint64 event = graph.upsert({}, u"event"_s, u"The singing battle"_s, u"Sung of."_s, {}, place);
        QVERIFY(Chronology::setWhen(graph, event, *EventTime::parse(uR"({"calendar": "gregorian", "at": "1066"})"_s),
                                    GraphMoment{.place = place, .anchor = {}}));
        GraphBuild::setBuiltTo(shelf.library, shelf.book, {shelf.book, 1, 1.0});
        AiVersions::write(shelf.library, shelf.book, AiVersions::Feature::Graph, {.version = 1, .to = BookPlace{1, 1.0}, .older = {}});
        AiVersions::write(shelf.library, shelf.book, AiVersions::Feature::Chronology, {.version = 1, .to = BookPlace{1, 1.0}, .older = {}});
        AiVersions::write(shelf.library, shelf.book, AiVersions::Feature::Style, {.version = 1, .to = BookPlace{1, 1.0}, .older = {}});
        const AiUpdate::Plan plan = AiUpdate::plan(shelf.library, {shelf.book});
        QCOMPARE(plan.books, 1);
        QVERIFY(plan.items.first().gains.join(u' ').contains(u"Wikidata"_s));
        const auto done = AiUpdate::run(shelf.library, plan, [](const AiRequest &, QString *answer, QString *) {
            *answer = uR"({"nodes": [{"kind": "event", "name": "The singing battle", "section": 1, "real": "Battle of Hastings",
 "when": {"calendar": "gregorian", "at": "1900"}, "timeline": "Elsewhere"}], "edges": []})"_s;
            return true;
        });
        QVERIFY(done.requests <= plan.requests);
        QCOMPARE(noteOf(shelf.library, event)->state, State::Found);
        // The time the book gave stays, and no other was taken from the answer.
        const auto told = Chronology::of(graph, event, GraphContext::readerKnows(shelf.library));
        QCOMPARE(told->times.size(), 2);
        QCOMPARE(Chronology::chosen(told->times)->time.on.at->text(), u"1066"_s);
        QVERIFY(
            std::ranges::none_of(told->timelines, [](const Chronology::Placed &placed) { return placed.timeline.name == "Elsewhere"_L1; }));
        QVERIFY(AiUpdate::behind(shelf.library).isEmpty());
    }

    void theCommandLineLooksUpAndTakesTheirWord() {
        StandIn wikidata;
        Shelf shelf;
        const qint64 event = named(shelf.library, shelf.book, u"Battle of Poitiers"_s);
        const auto run = [&](const QStringList &arguments) {
            QProcess process;
            process.start(QStringLiteral(OMABOOK_BINARY), QStringList{u"chronology"_s, u"lookup"_s} + arguments
                                                              + QStringList{u"--library"_s, shelf.library.root(), u"--json"_s});
            // The stand-in answers on this thread.
            if (!QTest::qWaitFor([&process] { return process.state() == QProcess::NotRunning; }, 60000))
                process.kill();
            return std::pair{process.exitCode(), QJsonDocument::fromJson(process.readAllStandardOutput()).object()};
        };
        Settings().setAiProvider(u"off"_s);
        const auto looked = run({QString::number(event)});
        QCOMPARE(looked.first, 0);
        QCOMPARE(looked.second.value("history"_L1).toObject().value("state"_L1).toString(), u"asked"_s);
        const auto picked = run({QString::number(event), u"--pick"_s, u"Q173077"_s});
        QCOMPARE(picked.first, 0);
        QCOMPARE(picked.second.value("history"_L1).toObject().value("state"_L1).toString(), u"picked"_s);
        QCOMPARE(run({u"off"_s}).first, 0);
        QVERIFY(!Settings().historyLookup());
        QCOMPARE(run({QString::number(event)}).first, 1);
    }
};

QTEST_MAIN(HistoryLookupTests)
#include "historylookup_tests.moc"
