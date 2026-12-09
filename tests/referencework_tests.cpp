// Reference works (#442, ADR 0025): a book's things looked up in a stand-in
// wiki through a stand-in reference-work plugin, then the graph and the
// chronology read as a reader at places before and after what the wiki
// cites. The wiki is a server on this computer and the plugin only reads its
// answers: nothing leaves the machine.

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <QtTest>
#include <algorithm>
#include <memory>

#include "bookops.h"
#include "chronicle.h"
#include "chronology.h"
#include "fixtures.h"
#include "graph.h"
#include "graphbuilder.h"
#include "graphcontext.h"
#include "graphtools.h"
#include "httpserver.h"
#include "hubgraphjob.h"
#include "library.h"
#include "referencelookup.h"
#include "referenceops.h"
#include "referenceworks.h"
#include "scriptplugin.h"
#include "scriptplugins.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

// The stand-in plugin: it knows the wiki's answers, and nothing else.
QByteArray manifest(const QStringList &permissions = {}) {
    const QJsonObject reference{
        {"title", "Stand-in wiki"},    {"host", "wiki.example.org"}, {"search", "/api/search?q={name}"},
        {"page", "/api/page?id={id}"}, {"link", "/wiki/{id}"},       {"covers", QJsonObject{{"authors", QJsonArray{"Brandon Sanderson"}}}}};
    return QJsonDocument(QJsonObject{{"name", "Stand-in wiki"},
                                     {"version", "1.0"},
                                     {"script", "main.js"},
                                     {"permissions", QJsonArray::fromStringList(permissions)},
                                     {"reference", reference}})
        .toJson();
}

const QByteArray script = R"js(
function searched(name, answer) {
    // A plugin that tries to have more asked than the wiki answered.
    if (name === "Kaladin")
        return ["Somewhere else"];
    return JSON.parse(answer).ids;
}
function read(id, answer) { return JSON.parse(answer); }
)js";

[[nodiscard]] QJsonObject cite(const QString &chapter, const QString &work = u"The Way of Kings"_s) {
    return {{"work", work}, {"chapter", chapter}};
}

[[nodiscard]] QJsonObject same(const QString &name, const QJsonObject &cited) {
    return {{"kind", "same"}, {"name", name}, {"cite", cited}};
}

// The wiki, as far as it is asked: a search by name, and a page by its id.
class StandInWiki {
public:
    StandInWiki() : m_server([this](const HttpRequest &request) { return answer(request); }) {
        const auto port = m_server.listen(QHostAddress::LocalHost, 0);
        qputenv("OMABOOK_REFERENCE_STANDIN", "http://127.0.0.1:" + QByteArray::number(port.value_or(0)));
    }
    StandInWiki(const StandInWiki &) = delete;
    StandInWiki &operator=(const StandInWiki &) = delete;
    ~StandInWiki() { qunsetenv("OMABOOK_REFERENCE_STANDIN"); }

    QHash<QString, QStringList> found; // the ids of the pages a name finds
    QHash<QString, QJsonObject> pages; // by id
    QStringList paths;                 // of every request
    QList<QUrlQuery> asked;

    // Every value sent, one to a line.
    [[nodiscard]] QStringList sent() const {
        QStringList values;
        for (const QUrlQuery &query : asked)
            for (const auto &[key, value] : query.queryItems(QUrl::FullyDecoded))
                values << value;
        return values;
    }

private:
    [[nodiscard]] HttpResponse answer(const HttpRequest &request) {
        paths << request.path;
        asked << request.query;
        if (request.path == "/api/search"_L1) {
            const QStringList ids = found.value(request.query.queryItemValue(u"q"_s, QUrl::FullyDecoded));
            return HttpResponse::json(200, QJsonDocument(QJsonObject{{"ids", QJsonArray::fromStringList(ids)}}).toJson());
        }
        const QString id = request.query.queryItemValue(u"id"_s, QUrl::FullyDecoded);
        return HttpResponse::json(pages.contains(id) ? 200 : 404, QJsonDocument(pages.value(id)).toJson());
    }

    HttpServer m_server;
};

ScriptServices servicesOf(Library &library, Settings &settings) {
    ScriptServices services;
    services.settings = &settings;
    services.library = [&library] { return &library; };
    return services;
}

// The plugin installed in `plugins`, running for the program, as the window's are.
struct Plugin {
    Plugin(const QString &plugins, Library &library, const QStringList &permissions = {}) {
        QVERIFY(QDir().mkpath(plugins + "/standwiki"));
        QVERIFY(Fixtures::write(plugins + "/standwiki/plugin.json", manifest(permissions)));
        QVERIFY(Fixtures::write(plugins + "/standwiki/main.js", script));
        set = std::make_unique<ScriptPlugins>(servicesOf(library, settings), plugins, nullptr, false);
        set->provideFormats();
    }
    Settings settings;
    std::unique_ptr<ScriptPlugins> set;
};

const QStringList kingsChapters{u"Prologue: To Kill"_s, u"Chapter 1: Stormblessed"_s, u"Chapter 2: Honor Is Dead"_s,
                                u"Interlude I-1: Ishikk"_s, u"Chapter 3: City of Bells"_s};

// A library of a Sanderson book, and one by someone else.
struct Shelf {
    QTemporaryDir dir;
    Library library{dir.filePath(u"Library"_s)};
    qint64 kings = 0, other = 0;

    Shelf() {
        if (!library.open())
            return;
        kings = book(u"The Way of Kings"_s, u"Brandon Sanderson"_s, kingsChapters);
        other = book(u"A Quiet Town"_s, u"Ann Author"_s, {u"Chapter 1"_s, u"Chapter 2"_s});
    }
    qint64 book(const QString &title, const QString &author, const QStringList &chapters) {
        QList<Fixtures::Chapter> written;
        for (const QString &chapter : chapters)
            written.append({chapter, u"<p>SECRETPROSE Wit said nothing of it in "_s + chapter + u".</p>"_s});
        const QString file = dir.filePath(title + u".epub"_s);
        if (!Fixtures::chapteredEpub(file, title, written))
            return 0;
        const qint64 id = library.add(file).id;
        BookMeta meta = library.book(id)->meta;
        meta.authors = {author};
        library.setMeta(id, meta);
        return id;
    }
    // The section a chapter of a book is, by its title in the contents.
    [[nodiscard]] int section(qint64 book, const QString &title) {
        QString error;
        const auto document = BookOps::open(&library, QString::number(book), &error);
        for (const TocEntry &entry : document ? document->toc() : QList<TocEntry>())
            if (entry.title == title)
                return entry.section;
        return -1;
    }
    [[nodiscard]] GraphPlace in(qint64 book, const QString &chapter, double fraction) { return {book, section(book, chapter), fraction}; }
    qint64 meet(const QString &kind, const QString &name, const GraphPlace &at) {
        return Graph(library).upsert({}, kind, name, {}, {}, at);
    }
    ReferenceLookup::Done look(qint64 book) { return ReferenceLookup::run(library, book, {book, 99, 1.0}, {}, ReferenceWorks::all()); }
    void readTo(const GraphPlace &at) { library.setProgress(at.bookId, {.place = at.inBook(), .percent = 50, .updated = 1'700'000'000}); }
    // The pages a reference work said something of a thing on, as a reader at a place in a book knows them.
    [[nodiscard]] QStringList linksAt(qint64 node, const GraphPlace &at) {
        readTo(at);
        const QJsonObject told = GraphOps::node(Graph::ofReader(library, at.bookId), node, 1, true, at.bookId, at);
        QStringList links;
        for (const auto &value : told.value("timeline"_L1).toArray())
            if (value.toObject().value("what"_L1).toString() == "lookedup"_L1 && !value.toObject().value("ahead"_L1).toBool())
                links << value.toObject().value("link"_L1).toString();
        return links;
    }
    // The relations of a thing as a reader at a place in a book knows them: "relation other".
    [[nodiscard]] QStringList relationsAt(qint64 node, const GraphPlace &at) {
        readTo(at);
        const QJsonObject told = GraphOps::node(Graph::ofReader(library, at.bookId), node, 1, false, at.bookId, at);
        QStringList relations;
        QHash<qint64, QString> names;
        for (const auto &value : told.value("nodes"_L1).toArray())
            names.insert(value.toObject().value("id"_L1).toInteger(), value.toObject().value("name"_L1).toString());
        for (const auto &value : told.value("edges"_L1).toArray()) {
            const QJsonObject edge = value.toObject();
            if (edge.value("source"_L1).toInteger() == node)
                relations << edge.value("kind"_L1).toString() + u' ' + names.value(edge.value("target"_L1).toInteger());
        }
        return relations;
    }
};

// Wit, met in chapter 1, whom the wiki has two pages of by that name: Hoid,
// which cites the name in chapter 1, and a page of namesakes.
qint64 namesakes(StandInWiki &wiki, Shelf &shelf) {
    const qint64 wit = shelf.meet(u"character"_s, u"Wit"_s, shelf.in(shelf.kings, kingsChapters.at(1), 0.5));
    shelf.meet(u"character"_s, u"Hoid"_s, shelf.in(shelf.kings, kingsChapters.at(0), 0.5));
    shelf.readTo(shelf.in(shelf.kings, kingsChapters.at(4), 1.0));
    wiki.found.insert(u"Wit"_s, {u"Hoid"_s, u"Wit (disambiguation)"_s});
    wiki.pages.insert(u"Hoid"_s, {{"title", "Hoid"},
                                  {"aliases", QJsonArray{"Wit"}},
                                  {"claims", QJsonArray{QJsonObject{{"kind", "name"}, {"name", "Wit"}, {"cite", cite(u"Chapter 1"_s)}},
                                                        same(u"Hoid"_s, cite(u"Chapter 1"_s))}}});
    wiki.pages.insert(u"Wit (disambiguation)"_s, {{"title", "Wit"}, {"claims", QJsonArray{}}});
    return wit;
}

} // namespace

class ReferenceWorkTests : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_home;

private slots:
    void initTestCase() {
        qputenv("HOME", m_home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", m_home.filePath(u"config"_s).toUtf8());
    }
    void init() { Settings().setPluginEnabled(u"folder:standwiki"_s, true); }

    // Two things a wiki says are one stay two, and are told to be the same
    // only to a reader who has read the chapter it cites.
    void samenessIsRevealedAtTheCitedChapterAndIsNoMerge() {
        StandInWiki wiki;
        Shelf shelf;
        Plugin plugin(shelf.dir.filePath(u"plugins"_s), shelf.library);
        const qint64 wit = shelf.meet(u"character"_s, u"Wit"_s, shelf.in(shelf.kings, kingsChapters.at(1), 0.5));
        const qint64 hoid = shelf.meet(u"character"_s, u"Hoid"_s, shelf.in(shelf.kings, kingsChapters.at(0), 0.5));
        wiki.found.insert(u"Wit"_s, {u"Hoid"_s});
        wiki.pages.insert(u"Hoid"_s, {{"title", "Hoid"},
                                      {"aliases", QJsonArray{"Wit", "Cephandrius"}},
                                      {"claims", QJsonArray{QJsonObject{{"kind", "name"}, {"name", "Wit"}, {"cite", cite(u"Chapter 3"_s)}},
                                                            same(u"Hoid"_s, cite(u"Chapter 3"_s))}}});

        const auto done = shelf.look(shelf.kings);
        QCOMPARE(done.placed, 2);
        QCOMPARE(done.refused, 0);
        QVERIFY(shelf.relationsAt(wit, shelf.in(shelf.kings, kingsChapters.at(2), 1.0)).isEmpty());
        QVERIFY(shelf.relationsAt(wit, shelf.in(shelf.kings, kingsChapters.at(4), 0.5)).isEmpty());
        QCOMPARE(shelf.relationsAt(wit, shelf.in(shelf.kings, kingsChapters.at(4), 1.0)), QStringList{u"same as Hoid"_s});
        // Each with the page it came from, to check, from the chapter it cites.
        QVERIFY(shelf.linksAt(wit, shelf.in(shelf.kings, kingsChapters.at(4), 0.5)).isEmpty());
        QCOMPARE(shelf.linksAt(wit, shelf.in(shelf.kings, kingsChapters.at(4), 1.0)).value(0), u"https://wiki.example.org/wiki/Hoid"_s);
        // Two things still: merging is the person's.
        QVERIFY(Graph(shelf.library).node(wit) && Graph(shelf.library).node(hoid));
        // Looked up once.
        const qsizetype asked = wiki.paths.size();
        QCOMPARE(shelf.look(shelf.kings).looked, 0);
        QCOMPARE(wiki.paths.size(), asked);
    }

    // A thing found by another name of a page is that page's only from the
    // chapter that cites the name: nothing of the page is told before it,
    // and nothing at all when no chapter cites it.
    void aPageFoundByAnotherNameWaitsForTheNamesCitation() {
        StandInWiki wiki;
        Shelf shelf;
        Plugin plugin(shelf.dir.filePath(u"plugins"_s), shelf.library);
        const qint64 wit = shelf.meet(u"character"_s, u"Wit"_s, shelf.in(shelf.kings, kingsChapters.at(1), 0.5));
        const qint64 midius = shelf.meet(u"character"_s, u"Midius"_s, shelf.in(shelf.kings, kingsChapters.at(1), 0.6));
        shelf.meet(u"character"_s, u"Cephandrius"_s, shelf.in(shelf.kings, kingsChapters.at(0), 0.5));
        wiki.found.insert(u"Wit"_s, {u"Hoid"_s});
        wiki.found.insert(u"Midius"_s, {u"Hoid"_s});
        wiki.pages.insert(u"Hoid"_s, {{"title", "Hoid"},
                                      {"aliases", QJsonArray{"Wit", "Cephandrius", "Midius"}},
                                      {"claims", QJsonArray{QJsonObject{{"kind", "name"}, {"name", "Wit"}, {"cite", cite(u"Chapter 3"_s)}},
                                                            same(u"Cephandrius"_s, cite(u"Prologue"_s))}}});
        shelf.look(shelf.kings);
        QVERIFY(shelf.relationsAt(wit, shelf.in(shelf.kings, kingsChapters.at(3), 1.0)).isEmpty());
        QCOMPARE(shelf.relationsAt(wit, shelf.in(shelf.kings, kingsChapters.at(4), 1.0)), QStringList{u"same as Cephandrius"_s});
        QVERIFY(shelf.relationsAt(midius, shelf.in(shelf.kings, kingsChapters.at(4), 1.0)).isEmpty());
    }

    // What has no citation, cites a book the library lacks, or a chapter
    // that can't surely be found, is left out.
    void aCitationThatCantBePlacedIsLeftOut() {
        StandInWiki wiki;
        Shelf shelf;
        Plugin plugin(shelf.dir.filePath(u"plugins"_s), shelf.library);
        const qint64 wit = shelf.meet(u"character"_s, u"Wit"_s, shelf.in(shelf.kings, kingsChapters.at(1), 0.5));
        shelf.meet(u"character"_s, u"Hoid"_s, shelf.in(shelf.kings, kingsChapters.at(0), 0.5));
        wiki.found.insert(u"Wit"_s, {u"Wit"_s});
        wiki.pages.insert(u"Wit"_s, {{"title", "Wit"},
                                     {"claims", QJsonArray{QJsonObject{{"kind", "same"}, {"name", "Hoid"}},
                                                           same(u"Hoid"_s, cite(u"Chapter 1"_s, u"Words of Radiance"_s)),
                                                           same(u"Hoid"_s, cite(u"Chapter 99"_s)), same(u"Hoid"_s, cite(u"Chapter"_s))}}});
        const auto done = shelf.look(shelf.kings);
        QCOMPARE(done.looked, 2);
        QCOMPARE(done.placed, 0);
        QVERIFY(shelf.relationsAt(wit, shelf.in(shelf.kings, kingsChapters.at(4), 1.0)).isEmpty());
    }

    // "Prologue" and "Interlude I-1" in a citation are sections of the edition too.
    void namedSectionsAreFound() {
        StandInWiki wiki;
        Shelf shelf;
        Plugin plugin(shelf.dir.filePath(u"plugins"_s), shelf.library);
        const qint64 wit = shelf.meet(u"character"_s, u"Wit"_s, shelf.in(shelf.kings, kingsChapters.at(0), 0.5));
        shelf.meet(u"character"_s, u"Hoid"_s, shelf.in(shelf.kings, kingsChapters.at(0), 0.2));
        shelf.meet(u"character"_s, u"Cephandrius"_s, shelf.in(shelf.kings, kingsChapters.at(0), 0.3));
        wiki.found.insert(u"Wit"_s, {u"Wit"_s});
        wiki.pages.insert(u"Wit"_s,
                          {{"title", "Wit"},
                           {"claims", QJsonArray{same(u"Hoid"_s, cite(u"Prologue"_s)), same(u"Cephandrius"_s, cite(u"Interlude I-1"_s))}}});
        QCOMPARE(shelf.look(shelf.kings).placed, 2);
        QCOMPARE(shelf.relationsAt(wit, shelf.in(shelf.kings, kingsChapters.at(0), 1.0)), QStringList{u"same as Hoid"_s});
        QCOMPARE(shelf.relationsAt(wit, shelf.in(shelf.kings, kingsChapters.at(3), 1.0)).size(), 2);
    }

    // A book the work doesn't cover is never asked about, and only names and
    // the ids the wiki answered leave, in the requests the plugin declared.
    void onlyTheNamesOfACoveredBooksThingsLeave() {
        StandInWiki wiki;
        Shelf shelf;
        Plugin plugin(shelf.dir.filePath(u"plugins"_s), shelf.library);
        shelf.meet(u"character"_s, u"Mara"_s, shelf.in(shelf.other, u"Chapter 1"_s, 0.5));
        QCOMPARE(shelf.look(shelf.other).looked, 0);
        QVERIFY(wiki.paths.isEmpty());

        shelf.meet(u"character"_s, u"Wit"_s, shelf.in(shelf.kings, kingsChapters.at(1), 0.5));
        wiki.found.insert(u"Wit"_s, {u"Hoid"_s});
        wiki.pages.insert(u"Hoid"_s, {{"title", "Hoid"}, {"aliases", QJsonArray{"Wit"}}, {"claims", QJsonArray{}}});
        // At most a search, and the ten pages a work may answer it with.
        QCOMPARE(ReferenceLookup::requests(shelf.library, shelf.kings, {shelf.kings, 99, 1.0}, ReferenceWorks::all()), 11);
        QCOMPARE(shelf.look(shelf.kings).looked, 1);
        QCOMPARE(wiki.paths, (QStringList{u"/api/search"_s, u"/api/page"_s}));
        QCOMPARE(wiki.sent(), (QStringList{u"Wit"_s, u"Hoid"_s}));
    }

    void aPluginThatAsksForHttpIsNoReferenceWork() {
        QTemporaryDir dir;
        Library library(dir.filePath(u"Library"_s));
        QVERIFY(library.open());
        Plugin plugin(dir.filePath(u"plugins"_s), library, {u"http"_s});
        QVERIFY(plugin.set->plugin(u"standwiki"_s) == nullptr);
        QVERIFY(ScriptManifest::read(dir.filePath(u"plugins/standwiki"_s)).problem.contains(u"http"_s));
        QVERIFY(ReferenceWorks::all().isEmpty());
    }

    void nothingIsAskedWhenTheWorkIsSwitchedOff() {
        StandInWiki wiki;
        Shelf shelf;
        Plugin plugin(shelf.dir.filePath(u"plugins"_s), shelf.library);
        shelf.meet(u"character"_s, u"Wit"_s, shelf.in(shelf.kings, kingsChapters.at(1), 0.5));
        wiki.found.insert(u"Wit"_s, {u"Hoid"_s});
        plugin.settings.setPluginEnabled(u"folder:standwiki"_s, false);
        plugin.set->reload();
        QVERIFY(!ReferenceLookup::due(shelf.library, shelf.kings, {shelf.kings, 99, 1.0}, ReferenceWorks::all()));
        QCOMPARE(shelf.look(shelf.kings).looked, 0);
        QVERIFY(wiki.paths.isEmpty());
    }

    // Several pages go by the name: nothing is placed, and the person is
    // asked, shown the pages; what they choose is placed as found, at the
    // chapters it cites.
    void namesakesWaitForThePerson() {
        StandInWiki wiki;
        Shelf shelf;
        Plugin plugin(shelf.dir.filePath(u"plugins"_s), shelf.library);
        const qint64 wit = namesakes(wiki, shelf);
        const auto done = shelf.look(shelf.kings);
        QCOMPARE(done.asked, 1);
        QCOMPARE(done.placed, 0);
        QVERIFY(shelf.relationsAt(wit, shelf.in(shelf.kings, kingsChapters.at(4), 1.0)).isEmpty());
        const QJsonArray waiting = ReferenceOps::waiting(shelf.library, ReferenceWorks::all()).value("waiting"_L1).toArray();
        QCOMPARE(waiting.size(), 1);
        QCOMPARE(waiting.first().toObject().value("thing"_L1).toInteger(), wit);
        QCOMPARE(waiting.first().toObject().value("candidates"_L1).toArray().size(), 2);

        QVERIFY(!ReferenceOps::pick(shelf.library, wit, {}, u"Elsewhere"_s, ReferenceWorks::all()));
        const auto picked = ReferenceOps::pick(shelf.library, wit, {}, u"Hoid"_s, ReferenceWorks::all());
        QVERIFY2(picked, qPrintable(Fixtures::whyNot(picked)));
        QCOMPARE(picked->value("placed"_L1).toInt(), 2);
        QVERIFY(ReferenceOps::waiting(shelf.library, ReferenceWorks::all()).value("waiting"_L1).toArray().isEmpty());
        QVERIFY(shelf.relationsAt(wit, shelf.in(shelf.kings, kingsChapters.at(1), 0.9)).isEmpty());
        QCOMPARE(shelf.relationsAt(wit, shelf.in(shelf.kings, kingsChapters.at(1), 1.0)), QStringList{u"same as Hoid"_s});
    }

    // The person says it is none of them: nothing is placed, and it waits no more.
    void namesakesTheyRefuseStayUnplaced() {
        StandInWiki wiki;
        Shelf shelf;
        Plugin plugin(shelf.dir.filePath(u"plugins"_s), shelf.library);
        const qint64 wit = namesakes(wiki, shelf);
        QCOMPARE(shelf.look(shelf.kings).asked, 1);
        shelf.readTo(shelf.in(shelf.kings, kingsChapters.at(4), 1.0));
        const auto refused = ReferenceOps::refuse(shelf.library, wit, {}, ReferenceWorks::all());
        QVERIFY2(refused, qPrintable(Fixtures::whyNot(refused)));
        QVERIFY(ReferenceOps::waiting(shelf.library, ReferenceWorks::all()).value("waiting"_L1).toArray().isEmpty());
        QVERIFY(!ReferenceOps::pick(shelf.library, wit, {}, u"Hoid"_s, ReferenceWorks::all()));
        QVERIFY(shelf.relationsAt(wit, shelf.in(shelf.kings, kingsChapters.at(4), 1.0)).isEmpty());
    }

    // A hub builds a book's graph without looking anything up; a computer looks up what the build met.
    void aHubLooksNothingUp() {
        StandInWiki wiki;
        Shelf shelf;
        Plugin plugin(shelf.dir.filePath(u"plugins"_s), shelf.library);
        wiki.found.insert(u"Wit"_s, {u"Wit"_s});
        wiki.pages.insert(u"Wit"_s, {{"title", "Wit"}, {"claims", QJsonArray{}}});
        QString error;
        const auto document = BookOps::open(&shelf.library, QString::number(shelf.kings), &error);
        QVERIFY(document);
        const int section = shelf.section(shelf.kings, kingsChapters.at(1));
        const GraphBuild::Asker ask = [section](const AiRequest &, QString *answer, QString *) {
            *answer =
                uR"({"nodes": [{"kind": "character", "name": "Wit", "summary": "A jester.", "section": %1}], "edges": []})"_s.arg(section);
            return true;
        };
        QVERIFY(HubGraphJob::buildWhole(shelf.library, *document, shelf.kings, ask, {}).complete);
        QVERIFY(Graph(shelf.library).named({}, u"character"_s, u"Wit"_s) > 0);
        QVERIFY(wiki.paths.isEmpty());
        GraphBuild::build(shelf.library, *document, shelf.kings, {shelf.kings, document->count() - 1, 1.0}, ask);
        QCOMPARE(wiki.sent().value(0), u"Wit"_s);
    }

    // What the plugin answers out of bounds is refused, counted, and not followed.
    void answersOutOfBoundsAreRefusedAndCounted() {
        StandInWiki wiki;
        Shelf shelf;
        Plugin plugin(shelf.dir.filePath(u"plugins"_s), shelf.library);
        shelf.meet(u"character"_s, u"Kaladin"_s, shelf.in(shelf.kings, kingsChapters.at(1), 0.5));
        shelf.meet(u"character"_s, u"Wit"_s, shelf.in(shelf.kings, kingsChapters.at(1), 0.6));
        QJsonArray aliases;
        for (int index = 0; index < 1000; ++index)
            aliases << u"Wit"_s;
        wiki.found.insert(u"Kaladin"_s, {u"Kaladin"_s});
        wiki.found.insert(u"Wit"_s, {u"Hoid"_s});
        wiki.pages.insert(u"Hoid"_s, {{"title", "Hoid"}, {"aliases", aliases}, {"claims", QJsonArray{}}});
        const auto done = shelf.look(shelf.kings);
        QCOMPARE(done.refused, 2);
        QVERIFY(!wiki.sent().contains(u"Somewhere else"_s));
    }

    // A date a book gives comes before the one a wiki gives, and the two
    // disagreeing is shown; one the book doesn't give is the wiki's, at its citation.
    void aBooksDateBeatsALookedUpOne() {
        StandInWiki wiki;
        Shelf shelf;
        Plugin plugin(shelf.dir.filePath(u"plugins"_s), shelf.library);
        Graph graph(shelf.library);
        const GraphPlace met = shelf.in(shelf.kings, kingsChapters.at(1), 0.5);
        const qint64 told = shelf.meet(u"event"_s, u"The Weeping"_s, met);
        const qint64 untold = shelf.meet(u"event"_s, u"The Everstorm"_s, met);
        QVERIFY(Chronology::setWhen(graph, told, *EventTime::parse(uR"({"calendar": "gregorian", "at": "1173"})"_s),
                                    GraphMoment{.place = met, .anchor = {}}));
        const QJsonObject when{{"calendar", "gregorian"}, {"at", "1174"}};
        for (const QString &name : {u"The Weeping"_s, u"The Everstorm"_s}) {
            wiki.found.insert(name, {name});
            wiki.pages.insert(
                name,
                {{"title", name}, {"claims", QJsonArray{QJsonObject{{"kind", "date"}, {"when", when}, {"cite", cite(u"Chapter 2"_s)}}}}});
        }
        QCOMPARE(shelf.look(shelf.kings).placed, 2);
        const auto dateOf = [&shelf](qint64 event, const GraphPlace &at) {
            shelf.readTo(at);
            const auto known = Chronology::of(Graph(shelf.library), event, GraphContext::readerKnows(shelf.library));
            return known ? Chronology::chosen(known->times) : std::nullopt;
        };
        QVERIFY(!dateOf(untold, shelf.in(shelf.kings, kingsChapters.at(1), 1.0)));
        const auto looked = dateOf(untold, shelf.in(shelf.kings, kingsChapters.at(2), 1.0));
        QVERIFY(looked && looked->looked);
        QCOMPARE(looked->time.on.at->text(), u"1174"_s);
        QCOMPARE(looked->looked->url(), u"https://wiki.example.org/wiki/The%20Everstorm"_s);
        QCOMPARE(dateOf(told, shelf.in(shelf.kings, kingsChapters.at(2), 1.0))->time.on.at->text(), u"1173"_s);
        const auto chronicle = Chronology::chronicle(
            Chronology::read(shelf.library, GraphContext::readerKnows(shelf.library), Chronology::tenants(shelf.library).first()));
        QList<qint64> contradicted;
        for (const Chronology::Lane &lane : chronicle.lanes)
            for (const Chronology::Contradiction &contradiction : lane.contradictions)
                if (contradiction.kind == Chronology::Contradiction::Kind::Times)
                    contradicted << contradiction.events;
        QVERIFY(contradicted.contains(told));
        QVERIFY(!contradicted.contains(untold));
    }

    // A claim is in the tenants of the book it cites; one that cites a book
    // of another tenant is left out.
    void aClaimKeepsToTheTenantsOfTheBookItCites() {
        StandInWiki wiki;
        Shelf shelf;
        Plugin plugin(shelf.dir.filePath(u"plugins"_s), shelf.library);
        const qint64 mistborn = shelf.book(u"Mistborn"_s, u"Brandon Sanderson"_s, {u"Chapter 1"_s, u"Chapter 2"_s});
        const qint64 fantasy = *shelf.library.addCollection(u"Fantasy"_s);
        const qint64 elsewhere = *shelf.library.addCollection(u"Elsewhere"_s);
        QVERIFY(shelf.library.putInCollection(fantasy, shelf.kings, true));
        QVERIFY(shelf.library.putInCollection(elsewhere, mistborn, true));
        const qint64 wit = shelf.meet(u"character"_s, u"Wit"_s, shelf.in(shelf.kings, kingsChapters.at(1), 0.5));
        shelf.meet(u"character"_s, u"Hoid"_s, shelf.in(shelf.kings, kingsChapters.at(0), 0.5));
        shelf.meet(u"character"_s, u"Cephandrius"_s, shelf.in(shelf.kings, kingsChapters.at(0), 0.6));
        wiki.found.insert(u"Wit"_s, {u"Wit"_s});
        wiki.pages.insert(u"Wit"_s, {{"title", "Wit"},
                                     {"claims", QJsonArray{same(u"Hoid"_s, cite(u"Chapter 1"_s, u"Mistborn"_s)),
                                                           same(u"Cephandrius"_s, cite(u"Chapter 2"_s))}}});
        QCOMPARE(shelf.look(shelf.kings).placed, 1);
        QCOMPARE(shelf.relationsAt(wit, shelf.in(shelf.kings, kingsChapters.at(4), 1.0)), QStringList{u"same as Cephandrius"_s});
        const auto lookedUp = [&](qint64 book) {
            const QList<GraphFact> facts = Graph::ofReader(shelf.library, book).facts(wit);
            return std::ranges::count_if(facts, [](const GraphFact &fact) { return fact.kind == LookedUp::factKind(); });
        };
        QVERIFY(lookedUp(shelf.kings) > 0);
        QCOMPARE(lookedUp(mistborn), 0);
    }
};

QTEST_MAIN(ReferenceWorkTests)
#include "referencework_tests.moc"
