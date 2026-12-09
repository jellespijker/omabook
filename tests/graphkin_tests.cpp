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
#include "graphscene.h"
#include "library.h"

// One person across the series of one universe (#433): books by an author in
// common, or of one world (a "world:" tag), are kin, and the model may join a
// character or an item of one to the same one in another; a book of another
// story never has its people joined to these, whatever their names.
namespace {

// A book of its own: the title in its text, as a library takes two books of
// one text for one book and gives the second the first one's number.
QByteArray story(const QString &title, const QString &line) {
    return title.toUtf8() + "\n\nChapter One\n\n" + line.toUtf8() + "\n\n"
           + QByteArray("The gulls wheeled over the grey water and the lamp turned through the night. ").repeated(20) + "\n";
}

struct Shelf {
    QTemporaryDir dir;
    Library library{dir.filePath("Library")};

    Shelf() { library.open(); }
    qint64 add(const QString &title, const QString &line, const QStringList &authors, const QString &series, const QStringList &tags = {}) {
        const QString file = dir.filePath(title + ".txt");
        Fixtures::write(file, story(title, line));
        const qint64 id = library.add(file).id;
        BookMeta meta = library.book(id)->meta;
        meta.title = title;
        meta.authors = authors;
        meta.series = series;
        meta.tags = tags;
        library.setMeta(id, meta);
        library.setReading(id, "read", 0, {});
        return id;
    }
    QList<GraphBuild::Passage> passages(qint64 id) {
        QString error;
        const auto document = BookOps::open(&library, QString::number(id), &error);
        return GraphBuild::passages(*document, std::nullopt, {id, 0, 1.0});
    }
    GraphBuild::Applied lay(qint64 id, const QString &answer) { return GraphBuild::apply(library, id, passages(id), answer); }
    // The characters of this name, or that go by it.
    QList<GraphNode> called(const QString &name) const {
        QList<GraphNode> found;
        for (const GraphNode &node : Graph(library).find({}, "character", QString(), 500))
            if (node.name.startsWith(name) || node.aliases().contains(name))
                found << node;
        return found;
    }
};

// A model's answer of one node (plain JSON objects: moc misreads a raw string
// with an apostrophe in it, and then finds no class in this file).
QString answer(const QJsonObject &node) {
    return QString::fromUtf8(QJsonDocument(QJsonObject{{"nodes", QJsonArray{node}}, {"edges", QJsonArray{}}}).toJson(QJsonDocument::Compact));
}

const QString hoidInMistborn = answer({{"kind", "character"}, {"name", "Hoid"}, {"aliases", QJsonArray{"Wit"}},
                                       {"summary", "A coachman who knows far more than he says."}, {"section", 0}});

// What a model answers for a book where the traveller goes by Wit, said to be
// the one listed from the other book, or not.
QString witAnswer(const QString &sameAs) {
    QJsonObject wit{{"kind", "character"}, {"name", "Wit"}, {"summary", "The king's jester, who mocks the court."}, {"section", 0}};
    if (!sameAs.isEmpty())
        wit.insert("same_as", sameAs);
    return answer(wit);
}

const QString sanderson = "Brandon Sanderson";

} // namespace

class GraphKinTests : public QObject {
    Q_OBJECT

private slots:
    // Kin: an author in common, or a world tag in common, whatever the series.
    void booksAreKinByAuthorOrWorld() {
        BookMeta mistborn, stormlight, other, tagged, alsoTagged;
        mistborn.authors = {sanderson};
        mistborn.series = "Mistborn";
        stormlight.authors = {"Robert Jordan", "brandon  sanderson"};
        stormlight.series = "The Stormlight Archive";
        other.authors = {"Ursula K. Le Guin"};
        tagged.authors = {"Someone"};
        tagged.tags = {"fantasy", "World:Cosmere"};
        alsoTagged.authors = {"Another"};
        alsoTagged.tags = {"world:cosmere"};
        QVERIFY(GraphBuild::kin(mistborn, stormlight));
        QVERIFY(!GraphBuild::kin(mistborn, other));
        QVERIFY(GraphBuild::kin(tagged, alsoTagged));
        QVERIFY(!GraphBuild::kin(tagged, other));
        QVERIFY(!GraphBuild::kin(BookMeta(), BookMeta())); // no author is no author in common
    }

    // A book of another series by the same author is shown the traveller,
    // with his other names, where its text names him; one by another author
    // is not, though its text names him too.
    void kinBooksAreShownTheirCharacters() {
        Shelf shelf;
        const qint64 mistborn = shelf.add("The Alloy of Law", "Hoid drove the coach.", {sanderson}, "Mistborn");
        const qint64 stormlight = shelf.add("The Way of Kings", "Wit mocked the highprinces.", {sanderson}, "The Stormlight Archive");
        const qint64 other = shelf.add("A Jester's Tale", "Wit mocked the highprinces.", {"Someone Else"}, "Jesters");
        QVERIFY(shelf.lay(mistborn, hoidInMistborn).nodes > 0);

        const QString offered = GraphBuild::elsewhere(shelf.library, stormlight, shelf.passages(stormlight));
        QVERIFY2(offered.contains("Hoid (character; also Wit; in The Alloy of Law)"), qPrintable(offered));
        QVERIFY(!GraphBuild::elsewhere(shelf.library, other, shelf.passages(other)).contains("Hoid"));
        // Not named by the text, not shown: a universe's whole cast would crowd the request.
        const qint64 quiet = shelf.add("Elantris", "Raoden woke in the city.", {sanderson}, "Elantris");
        QVERIFY(!GraphBuild::elsewhere(shelf.library, quiet, shelf.passages(quiet)).contains("Hoid"));
    }

    // Said to be the same, the character of a kin book joins the one node,
    // with the new name among its others; not said so, it is a person of its own.
    void theModelJoinsACharacterOfAKinBook() {
        Shelf shelf;
        const qint64 mistborn = shelf.add("The Alloy of Law", "Hoid drove the coach.", {sanderson}, "Mistborn");
        const qint64 stormlight = shelf.add("The Way of Kings", "Wit mocked the highprinces.", {sanderson}, "The Stormlight Archive");
        shelf.lay(mistborn, hoidInMistborn);
        shelf.lay(stormlight, witAnswer("Hoid"));
        const QList<GraphNode> hoid = shelf.called("Hoid");
        QCOMPARE(hoid.size(), 1);
        QVERIFY(hoid.first().aliases().contains("Wit"));
        const QList<GraphPlace> met = Graph(shelf.library).seen(hoid.first().id);
        QVERIFY(std::ranges::any_of(met, [&](const GraphPlace &at) { return at.bookId == stormlight; }));
        QVERIFY(std::ranges::any_of(met, [&](const GraphPlace &at) { return at.bookId == mistborn; }));

        // A world tag makes kin of books by other hands too.
        const qint64 tagged = shelf.add("Cosmere Tales", "Wit told a story.", {"Someone Else"}, "Tales", {"world:Cosmere"});
        BookMeta meta = shelf.library.book(mistborn)->meta;
        meta.tags << "world:Cosmere";
        shelf.library.setMeta(mistborn, meta);
        shelf.lay(tagged, witAnswer("Hoid"));
        QCOMPARE(shelf.called("Hoid").size(), 1);
    }

    // Another author's book, without the world, keeps its own Wit, even when
    // a model says it is the same as Hoid; and so does a kin book it isn't said of.
    void aCharacterOfAnotherStoryIsNeverJoined() {
        Shelf shelf;
        const qint64 mistborn = shelf.add("The Alloy of Law", "Hoid drove the coach.", {sanderson}, "Mistborn");
        const qint64 other = shelf.add("A Jester's Tale", "Wit mocked the court.", {"Someone Else"}, "Jesters");
        const qint64 kin = shelf.add("Warbreaker", "Wit mocked the court.", {sanderson}, "Warbreaker");
        shelf.lay(mistborn, hoidInMistborn);
        shelf.lay(other, witAnswer("Hoid"));
        shelf.lay(kin, witAnswer({}));
        const QList<GraphNode> hoid = shelf.called("Hoid");
        QCOMPARE(hoid.size(), 1);
        const QList<GraphPlace> met = Graph(shelf.library).seen(hoid.first().id);
        QVERIFY(std::ranges::all_of(met, [&](const GraphPlace &at) { return at.bookId == mistborn; }));
        QVERIFY(shelf.called("Wit").size() >= 2); // the jester's own, Warbreaker's own (and Hoid, who goes by it)
    }
};

QTEST_GUILESS_MAIN(GraphKinTests)
#include "graphkin_tests.moc"
