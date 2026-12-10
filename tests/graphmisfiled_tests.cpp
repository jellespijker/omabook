#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>
#include <algorithm>

#include "bookops.h"
#include "fixtures.h"
#include "graph.h"
#include "graphbuilder.h"
#include "library.h"

// A person or a thing of the story once put down as an idea (#452): said to
// be a character (or an item, a place, a group) later, the idea is folded
// into that thing, and is no longer where the person's mentions go. And what
// is no name at all (",", "3", "kind", a link) is never laid.
namespace {

struct Shelf {
    QTemporaryDir dir;
    Library library{dir.filePath("Library")};
    qint64 book = 0;

    Shelf() {
        library.open();
        const QString file = dir.filePath("Warbreaker.txt");
        Fixtures::write(file, "Warbreaker\n\nChapter One\n\nVivenna watched Siri ride away. Lightsong laughed.\n\n"
                                  + QByteArray("The colours of the city were bright in the morning sun. ").repeated(20) + "\n");
        book = library.add(file).id;
        library.setReading(book, "read", 0, {});
    }
    QList<GraphBuild::Passage> passages() {
        QString error;
        const auto document = BookOps::open(&library, QString::number(book), &error);
        return GraphBuild::passages(*document, std::nullopt, {book, 0, 1.0});
    }
    void lay(const QJsonArray &nodes) {
        GraphBuild::apply(
            library, book, passages(),
            QString::fromUtf8(QJsonDocument(QJsonObject{{"nodes", nodes}, {"edges", QJsonArray{}}}).toJson(QJsonDocument::Compact)));
    }
    QList<GraphNode> ofKind(const QString &kind) const {
        QList<GraphNode> found;
        for (const GraphNode &node : Graph(library).ofBook(book).nodes)
            if (node.kind == kind)
                found << node;
        return found;
    }
    QStringList namesOf(const QString &kind) const {
        QStringList names;
        for (const GraphNode &node : ofKind(kind))
            names << node.name;
        return names;
    }
};

QJsonObject thing(const QString &kind, const QString &name, const QStringList &aliases = {}) {
    return {{"kind", kind},
            {"name", name},
            {"summary", name + " of the story."},
            {"section", 0},
            {"aliases", QJsonArray::fromStringList(aliases)}};
}

} // namespace

class GraphMisfiledTests : public QObject {
    Q_OBJECT

private slots:
    // Put down as an idea first, a person said to be a character later is one,
    // and the idea is gone into her.
    void aPersonPutDownAsAnIdeaBecomesACharacter() {
        Shelf shelf;
        shelf.lay({thing("concept", "Vivenna")});
        QCOMPARE(shelf.namesOf("concept"), QStringList{"Vivenna"});
        shelf.lay({thing("character", "Vivenna")});
        QCOMPARE(shelf.namesOf("character"), QStringList{"Vivenna"});
        QVERIFY(shelf.namesOf("concept").isEmpty());
    }

    // An idea that took a person's name as one of its others: the person is
    // made under the name the model gives her, and takes the idea's name too.
    void anIdeaGoingByAPersonsNameIsFoldedIntoHer() {
        Shelf shelf;
        shelf.lay({thing("concept", "Vessel", {"Siri"})});
        shelf.lay({thing("character", "Siri")});
        const QList<GraphNode> people = shelf.ofKind("character");
        QCOMPARE(people.size(), 1);
        QCOMPARE(people.first().name, QString("Siri"));
        QVERIFY(people.first().aliases().contains("Vessel"));
        QVERIFY(shelf.namesOf("concept").isEmpty());
        // Named again, she is the one character still.
        shelf.lay({thing("character", "Siri")});
        QCOMPARE(shelf.ofKind("character").size(), 1);
    }

    // An idea that is one stays one: only a thing of the story takes it over.
    void anIdeaSaidToBeAnIdeaStaysOne() {
        Shelf shelf;
        shelf.lay({thing("concept", "BioChromatic Breath")});
        shelf.lay({thing("theme", "BioChromatic Breath")});
        QCOMPARE(shelf.namesOf("concept"), QStringList{"BioChromatic Breath"});
    }

    // What is no name is never laid, nor kept as another name.
    void whatIsNoNameIsNeverLaid() {
        Shelf shelf;
        shelf.lay({thing("concept", ","), thing("concept", "3"), thing("concept", "1:06:59"), thing("concept", "kind"),
                   thing("concept", "Edges"), thing("topic", "https://www.example.com"), thing("concept", "[name"),
                   thing("concept", "><li>Marasi"), thing("character", "Lightsong", {"[you have", "Lightsong the Bold"})});
        QCOMPARE(shelf.namesOf("concept"), QStringList());
        QCOMPARE(shelf.namesOf("topic"), QStringList());
        const QList<GraphNode> people = shelf.ofKind("character");
        QCOMPARE(people.size(), 1);
        QVERIFY(people.first().aliases().contains("Lightsong the Bold"));
        QVERIFY(!people.first().aliases().contains("[you have"));
    }
};

QTEST_GUILESS_MAIN(GraphMisfiledTests)
#include "graphmisfiled_tests.moc"
