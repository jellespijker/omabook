// A reference work in the window (#451): a thing whose lookup waits shows
// the pages of each work for the person to choose among, or to say it is
// none of them; and what a work's page placed of a thing (another name, a
// "same as", a "before" or "after") says so, with the page's link, only as
// far as the reader has read. Laid out at every size, in German and right to
// left. The work is the stand-in wiki on this computer (referencestandin.h).

#include <QQuickItem>
#include <QQuickStyle>
#include <QtTest>

#include "desk.h"
#include "graphmodel.h"
#include "referenceops.h"
#include "referencestandin.h"

using namespace Qt::StringLiterals;
using StandIn::cite;
using StandIn::kingsChapters;
using StandIn::same;

namespace {

// The desk's library with the stand-in wiki's plugin running and a book it covers.
struct Shelf {
    explicit Shelf(Desk &desk) : desk(desk), books{*desk.backend->library(), desk.dir.path()} {
        if (!StandIn::install(desk.dir.filePath(u"plugins"_s)))
            return;
        desk.settings->setPluginEnabled(u"folder:standwiki"_s, true);
        desk.backend->scripts()->reload();
        kings = books.book(u"The Way of Kings"_s, u"Brandon Sanderson"_s, kingsChapters);
    }
    [[nodiscard]] GraphPlace in(int chapter, double fraction) const { return books.in(kings, kingsChapters.at(chapter), fraction); }

    Desk &desk;
    StandIn::Books books;
    qint64 kings = 0;
};

// Wit, whom the wiki has two pages of by that name: Hoid, which cites the
// name and the sameness in chapter 1, and a page of namesakes.
[[nodiscard]] qint64 namesakes(StandIn::Wiki &wiki, Shelf &shelf) {
    const qint64 wit = shelf.books.meet(u"character"_s, u"Wit"_s, shelf.in(1, 0.5));
    shelf.books.meet(u"character"_s, u"Hoid"_s, shelf.in(0, 0.5));
    shelf.books.readTo(shelf.in(4, 1.0));
    wiki.found.insert(u"Wit"_s, {u"Hoid"_s, u"Wit (disambiguation)"_s});
    wiki.pages.insert(u"Hoid"_s, {{"title", "Hoid"},
                                  {"aliases", QJsonArray{"Wit"}},
                                  {"claims", QJsonArray{QJsonObject{{"kind", "name"}, {"name", "Wit"}, {"cite", cite(u"Chapter 1"_s)}},
                                                        same(u"Hoid"_s, cite(u"Chapter 1"_s))}}});
    wiki.pages.insert(u"Wit (disambiguation)"_s, {{"title", "Wit"}, {"claims", QJsonArray{}}});
    return wit;
}

// Every item of that name on screen.
[[nodiscard]] QList<QQuickItem *> shown(const Desk &desk, const QString &name) {
    QList<QQuickItem *> found;
    QList<QQuickItem *> items{desk.window->contentItem()};
    while (!items.isEmpty()) {
        QQuickItem *item = items.takeFirst();
        if (!item->isVisible())
            continue;
        if (item->objectName() == name && item->width() > 0 && item->height() > 0)
            found << item;
        items << item->childItems();
    }
    return found;
}

// What the details say came from a reference work: "what it says, the page's link".
[[nodiscard]] QStringList sources(const Desk &desk) {
    QStringList said;
    for (const QQuickItem *source : shown(desk, u"lookedUpSource"_s))
        said << source->property("about").toString() + u", "_s + source->property("link").toString();
    said.sort();
    return said;
}

// The pages offered for the person to choose among, by their ids.
[[nodiscard]] QStringList offered(const Desk &desk) {
    QStringList ids;
    for (const QQuickItem *pick : shown(desk, u"lookupPick"_s))
        ids << pick->property("page").toString();
    ids.sort();
    return ids;
}

[[nodiscard]] QStringList relations(const Desk &desk) {
    QStringList named;
    for (const QQuickItem *name : shown(desk, u"graphRelationName"_s))
        named << name->property("text").toString();
    return named;
}

// The library's graph, with a thing's details open.
[[nodiscard]] bool showThing(Desk &desk, qint64 thing) {
    desk.call("showGraph", QVariant(0));
    if (!QTest::qWaitFor([&desk] { return desk.shows(u"libraryGraph"_s); }, 5000))
        return false;
    QMetaObject::invokeMethod(desk.find(u"libraryGraph"_s), "showThing", Q_ARG(QVariant, thing));
    return QTest::qWaitFor([&desk] { return desk.shows(u"graphDetailsName"_s); }, 5000);
}

} // namespace

class ReferenceViewTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    // The pages are offered, nothing of them told; the one chosen is placed
    // as the command line's --pick places it, and the question goes.
    void namesakesAreChosenInTheWindow() {
        StandIn::Wiki wiki;
        Desk desk("en", QByteArray(), false);
        Shelf shelf(desk);
        QVERIFY(shelf.kings > 0);
        const qint64 wit = namesakes(wiki, shelf);
        QCOMPARE(shelf.books.look(shelf.kings).asked, 1);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(showThing(desk, wit));
        QTRY_VERIFY(desk.shows(u"lookupCard"_s));
        QCOMPARE(offered(desk), (QStringList{u"Hoid"_s, u"Wit (disambiguation)"_s}));
        QVERIFY(relations(desk).isEmpty());
        QVERIFY(sources(desk).isEmpty());

        for (QQuickItem *pick : shown(desk, u"lookupPick"_s))
            if (pick->property("page").toString() == "Hoid"_L1)
                QMetaObject::invokeMethod(pick, "clicked");
        QTRY_VERIFY_WITH_TIMEOUT(!desk.shows(u"lookupCard"_s), 10000);
        QTRY_COMPARE(relations(desk), QStringList{u"Hoid"_s});
        QTRY_COMPARE(sources(desk), QStringList{u"same as Hoid, https://wiki.example.org/wiki/Hoid"_s});
        QVERIFY(ReferenceOps::waiting(*desk.backend->library(), ReferenceWorks::all()).value("waiting"_L1).toArray().isEmpty());
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // None of them: nothing is placed, and it is asked no more.
    void noneOfThemPlacesNothing() {
        StandIn::Wiki wiki;
        Desk desk("en", QByteArray(), false);
        Shelf shelf(desk);
        const qint64 wit = namesakes(wiki, shelf);
        QCOMPARE(shelf.books.look(shelf.kings).asked, 1);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(showThing(desk, wit));
        QTRY_VERIFY(desk.shows(u"lookupNone"_s));
        const qsizetype asked = wiki.paths.size();
        QMetaObject::invokeMethod(desk.find(u"lookupNone"_s), "clicked");
        QTRY_VERIFY(!desk.shows(u"lookupCard"_s));
        QVERIFY(ReferenceOps::waiting(*desk.backend->library(), ReferenceWorks::all()).value("waiting"_L1).toArray().isEmpty());
        QVERIFY(relations(desk).isEmpty());
        QVERIFY(sources(desk).isEmpty());
        QCOMPARE(wiki.paths.size(), asked);
    }

    // Another name, a sameness and an order each say which page they came
    // from, from the chapter it cites and not before.
    void eachLookedUpFactShowsItsPageFromTheChapterItCites() {
        StandIn::Wiki wiki;
        Desk desk("en", QByteArray(), false);
        Shelf shelf(desk);
        const qint64 wit = shelf.books.meet(u"character"_s, u"Wit"_s, shelf.in(1, 0.5));
        shelf.books.meet(u"character"_s, u"Hoid"_s, shelf.in(0, 0.5));
        const qint64 weeping = shelf.books.meet(u"event"_s, u"The Weeping"_s, shelf.in(1, 0.5));
        const qint64 everstorm = shelf.books.meet(u"event"_s, u"The Everstorm"_s, shelf.in(0, 0.5));
        wiki.found.insert(u"Wit"_s, {u"Wit"_s});
        wiki.pages.insert(u"Wit"_s,
                          {{"title", "Wit"},
                           {"claims", QJsonArray{QJsonObject{{"kind", "name"}, {"name", "Cephandrius"}, {"cite", cite(u"Chapter 1"_s)}},
                                                 same(u"Hoid"_s, cite(u"Chapter 2"_s))}}});
        wiki.found.insert(u"The Weeping"_s, {u"The Weeping"_s});
        wiki.pages.insert(
            u"The Weeping"_s,
            {{"title", "The Weeping"},
             {"claims",
              QJsonArray{QJsonObject{{"kind", "order"}, {"name", "The Everstorm"}, {"order", "before"}, {"cite", cite(u"Chapter 3"_s)}}}}});
        QCOMPARE(shelf.books.look(shelf.kings).placed, 3);
        shelf.books.readTo(shelf.in(1, 0.9));
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        const auto at = [&](int chapter, double fraction, qint64 thing) {
            shelf.books.readTo(shelf.in(chapter, fraction));
            GraphFeed::announce();
            QTest::qWait(400);
            if (!showThing(desk, thing))
                return QStringList{u"not shown"_s};
            desk.settle();
            return sources(desk);
        };
        const QString wits = u"https://wiki.example.org/wiki/Wit"_s, weepings = u"https://wiki.example.org/wiki/The%20Weeping"_s;
        QVERIFY(at(1, 0.9, wit).isEmpty());
        QCOMPARE(at(2, 0.5, wit), QStringList{u"Cephandrius, "_s + wits});
        QCOMPARE(at(2, 1.0, wit), (QStringList{u"Cephandrius, "_s + wits, u"same as Hoid, "_s + wits}));
        QVERIFY(at(4, 0.9, weeping).isEmpty());
        QCOMPARE(at(4, 1.0, weeping), QStringList{u"before The Everstorm, "_s + weepings});
        // And on the other end of the order, which the page of the other told.
        QCOMPARE(at(4, 1.0, everstorm), QStringList{u"The Weeping before, "_s + weepings});
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void atEverySizeInGermanAndRightToLeft() {
        QStringList found;
        for (const QByteArray &language : {QByteArray("en"), QByteArray("de"), QByteArray("ar")}) {
            StandIn::Wiki wiki;
            Desk desk(language, language == "ar" ? lightTheme : QByteArray(), false);
            Shelf shelf(desk);
            const qint64 wit = namesakes(wiki, shelf);
            const qint64 other = shelf.books.meet(u"character"_s, u"Cephandrius"_s, shelf.in(0, 0.6));
            wiki.found.insert(u"Cephandrius"_s, {u"Cephandrius"_s});
            wiki.pages.insert(
                u"Cephandrius"_s,
                {{"title", "Cephandrius"},
                 {"claims",
                  QJsonArray{QJsonObject{{"kind", "name"}, {"name", "The jester with a long name"}, {"cite", cite(u"Chapter 1"_s)}},
                             same(u"Hoid"_s, cite(u"Chapter 1"_s))}}});
            shelf.books.look(shelf.kings);
            QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
            const auto look = [&](const QString &state) {
                for (const QSize &size : sizes()) {
                    QVERIFY(desk.resize(size));
                    desk.settle(1);
                    Survey survey{desk.window, desk.touch, {}};
                    survey.walk();
                    for (const QString &problem : std::as_const(survey.problems))
                        found << u"%1 %2x%3 %4: %5"_s.arg(QString::fromLatin1(language))
                                     .arg(size.width())
                                     .arg(size.height())
                                     .arg(state, problem);
                    desk.shot(u"reference-%1-%2-%3x%4"_s.arg(QString::fromLatin1(language), state).arg(size.width()).arg(size.height()));
                }
            };
            QVERIFY(showThing(desk, wit));
            QTRY_VERIFY(desk.shows(u"lookupCard"_s));
            look(u"asked"_s);
            QVERIFY(showThing(desk, other));
            QTRY_VERIFY(!sources(desk).isEmpty());
            look(u"found"_s);
            QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
        }
        QVERIFY2(found.isEmpty(), qPrintable(found.mid(0, 30).join(u'\n')));
    }
};

QTEST_MAIN(ReferenceViewTests)
#include "referenceview_tests.moc"
