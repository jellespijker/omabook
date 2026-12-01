// What the shelf holds (#356): each book once, what a view reads of it made
// when asked, and a change told only where what is shown changed.

#include <QSignalSpy>
#include <QtTest>

#include "booklistmodel.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] Book book(qint64 id, const QString &title) {
    Book made;
    made.id = id;
    made.meta.title = title;
    made.meta.authors = {u"Ann Author"_s};
    made.path = u"Ann Author/"_s + title;
    made.added = id;
    return made;
}

} // namespace

class ShelfBooksTests : public QObject {
    Q_OBJECT

private slots:
    void whatIsShownOfABookIsWhatItsMapSays() {
        const QList<Book> books{book(1, u"One"_s), book(2, u"Two"_s)};
        const QVariantMap launcher{{u"bookId"_s, -1}, {u"title"_s, u"Start"_s}, {u"plugin"_s, u"notes"_s}};
        const ShelfBooks shelf(books, {launcher}, u"/library"_s);
        QCOMPARE(shelf.size(), 3);
        QCOMPARE(shelf.shown(1), bookToMap(books.at(1), u"/library"_s));
        QCOMPARE(shelf.shown(2), launcherToMap(launcher));
        QCOMPARE(shelf.at(2).meta.title, u"Start"_s);
        // Asked again, the same.
        QCOMPARE(shelf.shown(1), bookToMap(books.at(1), u"/library"_s));
    }

    void moreBooksThanAreKeptAreStillShownRight() {
        QList<Book> books;
        for (qint64 id = 1; id <= 1000; ++id)
            books << book(id, u"Book %1"_s.arg(id));
        const ShelfBooks shelf(books, {}, u"/library"_s);
        for (qsizetype index = 0; index < shelf.size(); ++index)
            QCOMPARE(shelf.shown(index).value(u"title"_s).toString(), books.at(index).meta.title);
        QCOMPARE(shelf.shown(0).value(u"title"_s).toString(), u"Book 1"_s);
    }

    void booksReadAgainUnchangedLeaveTheShelfAlone() {
        BookListModel model;
        const QList<Book> books{book(1, u"One"_s), book(2, u"Two"_s)};
        model.setBooks(books, u"/library"_s);
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        model.setBooks(books, u"/library"_s);
        QCOMPARE(reset.size() + changed.size(), 0);
    }

    void aChangeOfAnyKindOfValueIsSeen() {
        const Book before = book(1, u"One"_s);
        Book numbered = before, listed = before, held = before;
        numbered.percent = 40;
        listed.formats = {u"epub"_s};
        held.paper = true;
        const ShelfBooks shelf({before}, {}, u"/library"_s);
        for (const Book &changed : {numbered, listed, held})
            QVERIFY(!ShelfBooks({changed}, {}, u"/library"_s).looksAs(shelf));
        QVERIFY(ShelfBooks({before}, {}, u"/library"_s).looksAs(shelf));
    }

    void aChangedBookAloneIsRedrawn() {
        BookListModel model;
        QList<Book> books{book(1, u"One"_s), book(2, u"Two"_s)};
        model.setBooks(books, u"/library"_s);
        const int role = model.roleNames().key("description");
        const int row = model.rowOf(2);
        QCOMPARE(model.data(model.index(row), role).toString(), QString());
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        books[1].meta.description = u"Said now"_s;
        model.setBooks(books, u"/library"_s);
        QCOMPARE(reset.size(), 0);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(changed.first().first().toModelIndex().row(), row);
        QCOMPARE(model.data(model.index(row), role).toString(), u"Said now"_s);
    }
};

QTEST_GUILESS_MAIN(ShelfBooksTests)
#include "shelfbooks_tests.moc"
