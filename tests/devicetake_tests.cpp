// Taking back from an e-reader what was read on it (#422): KOReader's
// sidecars read as Lua data, their highlights, notes and bookmarks, and the
// place and finishing taken into the library once, from a folder that stands
// in for a mounted e-reader.

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

#include "devicetake.h"
#include "fixtures.h"
#include "kindleclippings.h"
#include "koreaderdocument.h"
#include "koreadersamples.h"
#include "koreadersidecar.h"
#include "library.h"
#include "luatable.h"

using Fixtures::whyNot;
using namespace Qt::StringLiterals;

using KoreaderSamples::sidecarOf;

namespace {

[[nodiscard]] QList<Fixtures::Chapter> chapters() {
    return {{u"One"_s, u"<p>The harbour was quiet that night.</p>"_s},
            {u"Two"_s, u"<p>The lantern swung over the quay and the boats knocked.</p>"_s},
            {u"Three"_s, u"<p>She said she had \"never\" been to the island.</p><p>Morning came.</p>"_s}};
}

// The e-reader's folder, with the book's file copied onto it and its sidecar beside it, written at `at`.
[[nodiscard]] bool onDevice(const QString &device, const QString &book, const QString &name, const QByteArray &sidecar, qint64 at) {
    const QString copy = device + u'/' + name + u".epub"_s;
    const QString lua = device + u'/' + name + u".sdr/metadata.epub.lua"_s;
    if (!QDir().mkpath(device) || (!book.isEmpty() && !QFile::copy(book, copy)) || !QDir().mkpath(QFileInfo(lua).absolutePath())
        || !Fixtures::write(lua, sidecar))
        return false;
    QFile written(lua);
    return written.open(QIODevice::ReadWrite) && written.setFileTime(QDateTime::fromSecsSinceEpoch(at), QFileDevice::FileModificationTime);
}

// A Kobo's database as its own reader keeps it: the book, its chapters, and its marks.
[[nodiscard]] bool koboDatabase(const QString &device, const QStringList &statements) {
    const QString name = u"stand-in-kobo"_s;
    bool written = QDir().mkpath(device + u"/.kobo"_s);
    {
        QSqlDatabase database = QSqlDatabase::addDatabase(u"QSQLITE"_s, name);
        database.setDatabaseName(device + u"/.kobo/KoboReader.sqlite"_s);
        written = written && database.open();
        QSqlQuery query(database);
        const QStringList tables{
            u"CREATE TABLE content (ContentID TEXT, ContentType INTEGER, BookID TEXT, Title TEXT, Attribution TEXT, VolumeIndex INTEGER, "
            "___PercentRead INTEGER, ChapterIDBookmarked TEXT, ReadStatus INTEGER, DateLastRead TEXT)"_s,
            u"CREATE TABLE Bookmark (BookmarkID TEXT, VolumeID TEXT, ContentID TEXT, Text TEXT, Annotation TEXT, DateCreated TEXT, "
            "Type TEXT, Color INTEGER, Hidden TEXT)"_s};
        for (const QString &statement : tables + statements)
            written = written && query.exec(statement);
        database.close();
    }
    QSqlDatabase::removeDatabase(name);
    return written;
}

// A Kindle's clippings: a highlight with its note, a highlight alone, a bookmark,
// a German highlight, and an article's clip it doesn't know.
[[nodiscard]] QByteArray clippings() {
    return "\xEF\xBB\xBFHarbour (Ann Author)\r\n"
           "- Your Highlight on page 4 | Location 180-182 | Added on Wednesday, 4 November 2026 08:00:00\r\n\r\n"
           "said she had \"never\" been\r\n==========\r\n"
           "Harbour (Ann Author)\r\n"
           "- Your Note on page 4 | Location 182 | Added on Wednesday, 4 November 2026 08:01:00\r\n\r\n"
           "A lie?\r\n==========\r\n"
           "Harbour (Ann Author)\r\n"
           "- Your Highlight on page 2 | Location 90-91 | Added on Wednesday, 4 November 2026 08:05:00\r\n\r\n"
           "lantern swung over the quay\r\n==========\r\n"
           "Harbour (Ann Author)\r\n"
           "- Your Bookmark on page 5 | Location 200 | Added on Wednesday, 4 November 2026 08:10:00\r\n\r\n\r\n==========\r\n"
           "Der Hafen (Ann Author; Bo Fern)\r\n"
           "- Ihre Markierung bei Position 10-12 | Hinzugef\xC3\xBCgt am Mittwoch, 4. November 2026 08:00:00\r\n\r\n"
           "Morgen kam.\r\n==========\r\n"
           "Some Article (Somebody)\r\n"
           "- Clip This Article on Location 1 | Added on Wednesday, 4 November 2026 08:00:00\r\n\r\n"
           "words\r\n==========\r\n";
}
} // namespace

class DeviceTakeTest : public QObject {
    Q_OBJECT

private slots:
    void aLuaTableIsReadAsData() {
        const auto table = LuaTable::parse(KoreaderSamples::table);
        QVERIFY(table);
        QCOMPARE(table->value("a").toString(), u"x\"y\\z\nAB"_s);
        QCOMPARE(table->value("b").toDouble(), -1.5);
        QCOMPARE(table->value("3").toBool(), true);
        QCOMPARE(LuaTable::listOf(table->value("list")), (QVariantList{u"one"_s, u"two"_s, u"three"_s}));
        QCOMPARE(table->value("deep").toMap().value("n").toLongLong(), 12);
        QVERIFY(!table->value("deep").toMap().contains("gone"));
        QCOMPARE(table->value("last").toBool(), false);
        // UTF-8 written as bytes, as KOReader escapes it.
        QCOMPARE(LuaTable::parse(KoreaderSamples::utf8)->value("t").toString(), u"café"_s);

        // Anything but data is not a table.
        QVERIFY(!LuaTable::parse("return { os.execute('rm') }"));
        QVERIFY(!LuaTable::parse("return { [\"a\"] = \"open"));
        QVERIFY(!LuaTable::parse("return \"not a table\""));
        QVERIFY(!LuaTable::parse("return { } trailing"));
        QVERIFY(!LuaTable::parse(QByteArray(100, '{') + QByteArray(100, '}')));
    }

    void aSidecarSaysItsMarksAndPlace() {
        QCOMPARE(KoreaderSidecar::formatOf(u"metadata.epub.lua"_s), u"epub"_s);
        QCOMPARE(KoreaderSidecar::formatOf(u"metadata.pdf.lua.old"_s), QString());
        QCOMPARE(KoreaderSidecar::formatOf(u"metadata.lua"_s), QString());

        const auto sidecar = KoreaderSidecar::read(sidecarOf(u"abc"_s, u"Harbour"_s, 0.75, true, u"Ada Lane\\nBo Fern"_s), u"epub"_s);
        QVERIFY(sidecar);
        QCOMPARE(sidecar->document, u"abc"_s);
        QCOMPARE(sidecar->title, u"Harbour"_s);
        QCOMPARE(sidecar->authors, (QStringList{u"Ada Lane"_s, u"Bo Fern"_s}));
        QCOMPARE(sidecar->percentage, 0.75);
        QVERIFY(sidecar->finished);
        QCOMPARE(sidecar->marks.size(), 3);
        const auto &highlight = sidecar->marks.at(0);
        QCOMPARE(highlight.kind, u"highlight"_s);
        QCOMPARE(highlight.quote, u"lantern swung over the quay"_s);
        QCOMPARE(highlight.color, QString()); // yellow is Omabook's first
        QCOMPARE(KoreaderDocument::placeOf(highlight.page, 0, u"epub"_s, {}).section, 1);
        QCOMPARE(highlight.created, QDateTime::fromString(u"2026-11-02 21:14:05"_s, u"yyyy-MM-dd HH:mm:ss"_s).toSecsSinceEpoch());
        QCOMPARE(sidecar->marks.at(1).kind, u"margin-note"_s);
        QCOMPARE(sidecar->marks.at(1).note, u"Her first lie.\nOr is it?"_s);
        QCOMPARE(sidecar->marks.at(1).color, u"blue"_s);
        QCOMPARE(sidecar->marks.at(2).kind, u"bookmark"_s);
        QCOMPARE(sidecar->marks.at(2).quote, u"Three"_s);
        QVERIFY(sidecar->marks.at(0).id != sidecar->marks.at(1).id);

        // The tables KOReader kept before: highlights by page, and bookmarks beside them.
        const auto older = KoreaderSidecar::read(KoreaderSamples::older, u"epub"_s);
        QVERIFY(older);
        QCOMPARE(older->marks.size(), 2);
        QCOMPARE(older->marks.at(0).quote, u"an old highlight"_s);
        QCOMPARE(older->marks.at(1).kind, u"bookmark"_s);
        QCOMPARE(KoreaderDocument::placeOf(older->marks.at(1).page, 0, u"epub"_s, {}).section, 4);
        QVERIFY(!KoreaderSidecar::read("this is not Lua data", u"epub"_s));
    }

    void whatWasReadComesBackOnce() {
        QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        QVERIFY(Fixtures::chapteredEpub(dir.filePath("harbour.epub"), "Harbour", chapters()));
        const qint64 id = library.add(dir.filePath("harbour.epub")).id;
        const QString device = dir.filePath("KOBOeReader");
        QVERIFY(QDir().mkpath(device + "/.kobo"));
        const QString file = library.formatPath(id, "epub");
        const qint64 at = QDateTime::currentSecsSinceEpoch() + 60;
        QVERIFY(onDevice(device, file, "Harbour - Ada Lane", sidecarOf(KoreaderDocument::hash(file), "Harbour", 0.8, false), at));

        // A dry run says what would come, and brings nothing.
        const auto dry = DeviceTake::take(library, device, true);
        QVERIFY2(dry, qPrintable(whyNot(dry)));
        QCOMPARE(dry->device, u"Kobo"_s);
        QCOMPARE(dry->taken.size(), 1);
        QCOMPARE(dry->taken.first().highlights, 1);
        QVERIFY(library.annotations(id).isEmpty());
        QCOMPARE(library.progress(id).updated, 0);

        const auto taken = DeviceTake::take(library, device);
        QVERIFY2(taken, qPrintable(whyNot(taken)));
        QCOMPARE(taken->taken.size(), 1);
        const DeviceTake::Taken &book = taken->taken.first();
        QCOMPARE(book.book, id);
        QCOMPARE(book.highlights, 1);
        QCOMPARE(book.notes, 1);
        QCOMPARE(book.bookmarks, 1);
        QVERIFY(book.place);
        QVERIFY(!book.finished);
        QVERIFY(taken->left.isEmpty());
        const QList<Annotation> here = library.annotations(id);
        QCOMPARE(here.size(), 3);
        const auto note = std::ranges::find_if(here, [](const Annotation &each) { return each.kind == "margin-note"; });
        QVERIFY(note != here.end());
        QCOMPARE(note->note, u"Her first lie.\nOr is it?"_s);
        QCOMPARE(note->quote, u"said she had \"never\" been"_s);
        QCOMPARE(note->place.section, 2);
        QCOMPARE(library.progress(id).updated, at);
        QCOMPARE(library.progress(id).place.section, 2);
        QCOMPARE(taken->toJson().value("books").toArray().first().toObject().value("highlights").toInt(), 1);

        // Taken again, nothing comes; one removed here doesn't come back.
        library.removeAnnotation(note->id);
        const auto again = DeviceTake::take(library, device);
        QVERIFY2(again, qPrintable(whyNot(again)));
        QVERIFY(again->taken.isEmpty());
        QCOMPARE(library.annotations(id).size(), 2);
    }

    void aBookIsFoundByItsTitleOrSaidNotToBeThere() {
        QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        QVERIFY(Fixtures::chapteredEpub(dir.filePath("harbour.epub"), "Harbour", chapters()));
        const qint64 id = library.add(dir.filePath("harbour.epub")).id;
        library.setProgress(id, {.place = {.section = 0, .fraction = 0}, .percent = 10, .updated = 1000});
        const QString device = dir.filePath("reader");
        // Another edition's file: its hash is no file of the library's, its title and authors are the book's.
        const qint64 at = QDateTime::currentSecsSinceEpoch() - 60;
        QVERIFY(Fixtures::chapteredEpub(dir.filePath("other.epub"), "Harbour (another edition)", chapters()));
        QVERIFY(onDevice(device, dir.filePath("other.epub"), "Harbour", sidecarOf(u"0000"_s, u"Harbour"_s, 1, true), at));
        QVERIFY(onDevice(device, {}, "Unknown", sidecarOf(u"1111"_s, u"A Book Not Here"_s, 0.5, false), at));
        QVERIFY(QDir().mkpath(device + "/Broken.sdr") && Fixtures::write(device + "/Broken.sdr/metadata.epub.lua", "return { oops"));

        const auto taken = DeviceTake::take(library, device);
        QVERIFY2(taken, qPrintable(whyNot(taken)));
        QCOMPARE(taken->device, QString());
        QCOMPARE(taken->taken.size(), 1);
        QCOMPARE(taken->taken.first().book, id);
        QVERIFY(taken->taken.first().place);
        QVERIFY(taken->taken.first().finished);
        QCOMPARE(library.book(id)->status(), u"read"_s);
        QCOMPARE(library.progress(id).percent, 100.0);
        QCOMPARE(taken->left.size(), 2);
        QCOMPARE(taken->left.at(0).why.code(), Failure::Code::SidecarUnreadable);
        QCOMPARE(taken->left.at(1).why.code(), Failure::Code::NotInLibrary);
        QCOMPARE(taken->left.at(1).why.arguments(), QStringList{u"A Book Not Here"_s});

        // A place on the device earlier than the library's stays behind.
        library.setProgress(id, {.place = {.section = 1, .fraction = 0}, .percent = 40, .updated = at + 3600});
        const auto earlier = DeviceTake::take(library, device);
        QVERIFY(earlier && earlier->taken.isEmpty());
        QCOMPARE(library.progress(id).percent, 40.0);

        // No e-reader there.
        const auto none = DeviceTake::take(library, dir.filePath("gone"));
        QVERIFY(!none);
        QCOMPARE(none.error().code(), Failure::Code::NoDeviceFolder);
    }

    void whatAKoboReadComesBackOnce() {
        QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        QVERIFY(Fixtures::chapteredEpub(dir.filePath("harbour.epub"), "Harbour", chapters()));
        const qint64 id = library.add(dir.filePath("harbour.epub")).id;
        const QString device = dir.filePath("KOBOeReader");
        QVERIFY(QDir().mkpath(device + "/Books"));
        QVERIFY(QFile::copy(library.formatPath(id, "epub"), device + "/Books/Harbour.epub"));
        const QString book = u"file:///mnt/onboard/Books/Harbour.epub"_s;
        const QString three = book + u"#(2)chapter3.xhtml"_s;
        QVERIFY(koboDatabase(
            device,
            {u"INSERT INTO content VALUES ('%1', 6, NULL, 'Harbour', 'Ann Author', -1, 55, '%2', 1, '2026-11-05T09:00:00Z')"_s.arg(book,
                                                                                                                                   three),
             u"INSERT INTO content VALUES ('%1#(1)chapter2.xhtml', 9, '%1', 'Two', NULL, 1, 0, NULL, 0, NULL)"_s.arg(book),
             u"INSERT INTO content VALUES ('%2', 9, '%1', 'Three', NULL, 2, 0, NULL, 0, NULL)"_s.arg(book, three),
             u"INSERT INTO content VALUES ('file:///mnt/onboard/Elsewhere.epub', 6, NULL, 'Not Here', 'Someone', -1, 10, NULL, 1, "
             "'2026-11-01T09:00:00Z')"_s,
             u"INSERT INTO Bookmark VALUES ('b1', '%1', '%1#(1)chapter2.xhtml', 'lantern swung over the quay', NULL, "
             "'2026-11-04T08:00:00.000', 'highlight', 2, 'false')"_s.arg(book),
             u"INSERT INTO Bookmark VALUES ('b2', '%1', '%2', 'said she had', 'A lie?', '2026-11-04T08:05:00Z', 'note', 0, 'false')"_s.arg(
                 book, three),
             u"INSERT INTO Bookmark VALUES ('b3', '%1', '%2', NULL, NULL, '2026-11-04T08:10:00Z', 'dogear', NULL, 'false')"_s.arg(book,
                                                                                                                                  three),
             u"INSERT INTO Bookmark VALUES ('b4', '%1', '%2', 'hidden one', NULL, '2026-11-04T08:20:00Z', 'highlight', 0, 'true')"_s.arg(
                 book, three)}));

        const auto taken = DeviceTake::take(library, device);
        QVERIFY2(taken, qPrintable(whyNot(taken)));
        QCOMPARE(taken->device, u"Kobo"_s);
        QCOMPARE(taken->taken.size(), 1);
        const DeviceTake::Taken &harbour = taken->taken.first();
        QCOMPARE(harbour.book, id);
        QCOMPARE(harbour.from, u"Books/Harbour.epub"_s);
        QCOMPARE(harbour.highlights, 1);
        QCOMPARE(harbour.notes, 1);
        QCOMPARE(harbour.bookmarks, 1);
        QVERIFY(harbour.place);
        QCOMPARE(taken->left.size(), 1);
        QCOMPARE(taken->left.first().why.code(), Failure::Code::NotInLibrary);
        const QList<Annotation> here = library.annotations(id);
        QCOMPARE(here.size(), 3);
        const auto highlight = std::ranges::find_if(here, [](const Annotation &each) { return each.kind == "highlight"; });
        QVERIFY(highlight != here.end());
        QCOMPARE(highlight->place.section, 1);
        QCOMPARE(highlight->color, u"blue"_s);
        QCOMPARE(highlight->created, QDateTime::fromString(u"2026-11-04T08:00:00Z"_s, Qt::ISODate).toSecsSinceEpoch());
        QCOMPARE(library.progress(id).place.section, 2);
        QCOMPARE(library.progress(id).percent, 55.0);
        QCOMPARE(library.progress(id).updated, QDateTime::fromString(u"2026-11-05T09:00:00Z"_s, Qt::ISODate).toSecsSinceEpoch());

        const auto again = DeviceTake::take(library, device);
        QVERIFY(again && again->taken.isEmpty());
        QCOMPARE(library.annotations(id).size(), 3);

        // A database that isn't one is named, and KOReader's sidecars are taken all the same.
        QVERIFY(Fixtures::write(device + "/.kobo/KoboReader.sqlite", "not a database"));
        const auto broken = DeviceTake::take(library, device);
        QVERIFY2(broken, qPrintable(whyNot(broken)));
        QCOMPARE(broken->left.size(), 1);
        QCOMPARE(broken->left.first().why.code(), Failure::Code::KoboUnreadable);
    }

    void aKindlesClippingsAreRead() {
        const QList<KindleClippings::Clipping> read = KindleClippings::read(QString::fromUtf8(clippings()));
        QCOMPARE(read.size(), 4);
        QCOMPARE(read.at(0).title, u"Harbour"_s);
        QCOMPARE(read.at(0).authors, QStringList{u"Ann Author"_s});
        QCOMPARE(read.at(0).kind, u"margin-note"_s);
        QCOMPARE(read.at(0).quote, u"said she had \"never\" been"_s);
        QCOMPARE(read.at(0).note, u"A lie?"_s);
        QCOMPARE(read.at(0).created, QDateTime(QDate(2026, 11, 4), QTime(8, 0)).toSecsSinceEpoch());
        QCOMPARE(read.at(1).kind, u"highlight"_s);
        QCOMPARE(read.at(2).kind, u"bookmark"_s);
        QCOMPARE(read.at(3).title, u"Der Hafen"_s);
        QCOMPARE(read.at(3).authors, (QStringList{u"Ann Author"_s, u"Bo Fern"_s}));
        QCOMPARE(read.at(3).kind, u"highlight"_s);
        QCOMPARE(read.at(3).created, 0);
        QVERIFY(read.at(0).id != read.at(1).id);
    }

    void whatAKindleMarkedComesBackOnce() {
        QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        QVERIFY(Fixtures::chapteredEpub(dir.filePath("harbour.epub"), "Harbour", chapters()));
        const qint64 id = library.add(dir.filePath("harbour.epub")).id;
        const QString device = dir.filePath("Kindle");
        QVERIFY(QDir().mkpath(device + "/system") && QDir().mkpath(device + "/documents"));
        QVERIFY(Fixtures::write(device + "/documents/My Clippings.txt", clippings()));

        const auto taken = DeviceTake::take(library, device);
        QVERIFY2(taken, qPrintable(whyNot(taken)));
        QCOMPARE(taken->device, u"Kindle"_s);
        QCOMPARE(taken->taken.size(), 1);
        QCOMPARE(taken->taken.first().book, id);
        QCOMPARE(taken->taken.first().highlights, 1);
        QCOMPARE(taken->taken.first().notes, 1);
        QCOMPARE(taken->taken.first().bookmarks, 0);
        QVERIFY(!taken->taken.first().place);
        QCOMPARE(taken->left.size(), 1);
        QCOMPARE(taken->left.first().why.arguments(), QStringList{u"Der Hafen"_s});
        QCOMPARE(library.annotations(id).size(), 2);

        const auto again = DeviceTake::take(library, device);
        QVERIFY(again && again->taken.isEmpty());
        QCOMPARE(library.annotations(id).size(), 2);
    }
};

QTEST_GUILESS_MAIN(DeviceTakeTest)
#include "devicetake_tests.moc"
