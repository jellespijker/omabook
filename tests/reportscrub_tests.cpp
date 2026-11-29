// Nothing personal leaves in a report (#17): a corpus of made-up messages with
// real-looking personal data comes out clean, only the fields there are for a
// report are sent, and a log call that would put a book's text into one fails
// here before it is ever written.

#include <QDir>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QtTest>

#include "reportevent.h"
#include "reportscrub.h"

using namespace Qt::StringLiterals;

namespace {

// A computer and a person that don't exist.
const ReportScrub::Place place{.home = u"/home/marieke"_s,
                               .libraries = {u"/home/marieke/Boeken"_s, u"/mnt/shelf/Mijn Bibliotheek"_s},
                               .people = {u"marieke"_s, u"vuurtoren-laptop"_s},
                               .plugins = {u"storyteller"_s, u"notebooks"_s}};

// What no report may hold, in whatever case: names, places, titles, what was
// asked and answered, addresses and keys.
const QStringList secrets{
    u"marieke"_s,  u"vries"_s,    u"boeken"_s,      u"geheim"_s,      u"vuurtoren"_s,  u"darkness"_s, u"le guin"_s,
    u"wind"_s,     u"rothfuss"_s, u"example.org"_s, u"example.com"_s, u"sk-proj"_s,    u"9f8a7b6c"_s, u"eyJ"_s,
    u"c2lnbmF0"_s, u"978"_s,      u"441478"_s,      u"lantern"_s,     u"tidewarden"_s, u"mira"_s,     u"tail1234"_s,
    u"192.168"_s,  u"fe80"_s,     u"Q2x4b3J3"_s,    u"kafka"_s,       u"murakami"_s,   u"红楼梦"_s,   u"bibliotheek"_s,
    u"12345678"_s, u"hunter2"_s,  u"diagnosis"_s,   u"Zebra"_s,       u"quixote"_s,    u"6.29.1"_s,
};

[[nodiscard]] QStringList corpus() {
    return {
        u"Could not read /home/marieke/Boeken/Anna de Vries/Het geheim van de vuurtoren.epub: broken zip"_s,
        u"No entry could be made for /mnt/shelf/Mijn Bibliotheek/Ursula Le Guin/The Left Hand of Darkness.epub in /home/marieke"_s,
        u"The entry of The Left Hand of Darkness was deleted, but its folder can't go to the trash;"_s,
        u"The Name of the Wind by Patrick Rothfuss could not be opened"_s,
        u"The graph of Kafka am Strand von Haruki Murakami failed - timed out"_s,
        u"无法打开 红楼梦.epub"_s,
        u"mail to marieke.devries@example.org failed"_s,
        u"scp marieke@vuurtoren-laptop:Boeken refused"_s,
        u"GET https://api.example.com/v1/books?token=9f8a7b6c5d4e&q=lantern failed with 401"_s,
        u"the token sk-proj-9f8a7b6c5d4e3f2a1b0c9d8e7f6a5b4c was refused"_s,
        u"Authorization: Bearer eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiJtYXJpZWtlIn0.c2lnbmF0dXJl"_s,
        u"A session for the key SHA256:Q2x4b3J3ZXJ0eXVpb3Bhc2RmZ2hqa2w3OTAx began with something other than a hello"_s,
        u"password=hunter2 refused"_s,
        u"ISBN 978-0-441-47812-5 not found, nor 0441478123"_s,
        u"the question 'who is the lantern keeper?' failed"_s,
        u"couldn't keep the answer \"Mira meets the Tidewarden\" of the book"_s,
        u"couldn't keep “Mira's diagnosis” or ‘Zebra Quixote’ or „Tidewarden“ or «lantern»"_s,
        u"unterminated quote \"Mira meets the Tidewarden"_s,
        u"vuurtoren-laptop.tail1234.ts.net:22 did not answer; 192.168.6.29 and fe80::1c2d:3e4f:5a6b asked"_s,
        u"goodreads account 12345678-marieke-de-vries could not be read"_s,
        u"file:///home/marieke/Boeken/Don%20Quixote.pdf can't be opened"_s,
        u"~/Documents/diagnosis.pdf: permission denied"_s,
        u"Zebra.mobi is damaged"_s,
        u"QFile::copy: Zebra Quixote/6.29.1: No such file or directory"_s,
    };
}

[[nodiscard]] QStringList found(const QString &said) {
    QStringList leaked;
    for (const QString &secret : secrets) {
        // A short one only as a word of its own: "window" holds "wind".
        const QRegularExpression whole(u"(?<![a-z])"_s + QRegularExpression::escape(secret) + u"(?![a-z])"_s,
                                       QRegularExpression::CaseInsensitiveOption);
        if (secret.size() <= 4 ? said.contains(whole) : said.contains(secret, Qt::CaseInsensitive))
            leaked << secret;
    }
    return leaked;
}

[[nodiscard]] Reports::Event personalEvent() {
    const QString line = corpus().join(u' ');
    Reports::Event event{.id = u"a0b1c2d3e4f5a0b1c2d3e4f5a0b1c2d3"_s,
                         .when = QDateTime::currentDateTimeUtc(),
                         .level = u"error"_s,
                         .category = u"library"_s,
                         .message = line,
                         .plugin = u"marieke's own plugin"_s,
                         .signal = {},
                         .exception = {},
                         .frames = {{.address = 0, .file = u"/home/marieke/plugin/Zebra.qml"_s, .line = 3, .function = u"mira()"_s},
                                    {.address = 0x1234, .file = u"/build/src/library.cpp"_s, .line = 12, .function = u"Library::add"_s}},
                         .images = {{.start = 0x1000, .end = 0x2000, .buildId = u"f1c3bcc0279865fe"_s, .name = u"omabook"_s},
                                    {.start = 0x3000, .end = 0x4000, .buildId = u"Mira"_s, .name = u"/home/marieke/libzebra.so"_s}},
                         .crumbs = {},
                         .system = {.release = u"omabook@1.2.3"_s,
                                    .environment = u"release"_s,
                                    .program = u"window"_s,
                                    .os = u"arch"_s,
                                    .osVersion = u"rolling"_s,
                                    .kernel = u"7.3.6-3-marieke"_s,
                                    .arch = u"x86_64"_s,
                                    .qt = u"6.10.0"_s}};
    for (const QString &message : corpus()) {
        event.crumbs << Reports::Crumb{event.when, u"warning"_s, u"library"_s, {}, message};
        event.crumbs << Reports::Crumb{event.when, u"info"_s, u"plugins"_s, u"storyteller"_s, message};
        event.crumbs << Reports::Crumb{event.when, u"info"_s, u"Zebra"_s, {}, message};
    }
    return event;
}

// The log calls in `code`, each from its macro to the semicolon that ends it,
// with what is written in the code as text, and the comments, taken out.
[[nodiscard]] QStringList logCalls(const QString &code) {
    static const QRegularExpression start(u"\\bq(?:C)?(?:Debug|Info|Warning|Critical|Fatal)\\s*\\("_s);
    static const QRegularExpression written(uR"re((?:u8|u|U|L)?"(?:[^"\\\n]|\\.)*"(?:_s|_L1)?)re"_s);
    static const QRegularExpression comment(u"//[^\\n]*"_s);
    QString bare = code;
    bare.replace(written, u"\"\""_s).remove(comment);
    QStringList calls;
    for (auto matches = start.globalMatch(bare); matches.hasNext();) {
        const qsizetype from = matches.next().capturedStart();
        const qsizetype end = bare.indexOf(u';', from);
        calls << bare.mid(from, end < 0 ? -1 : end - from).simplified();
    }
    return calls;
}

// What names a book's text, a person's words or what a model said. A reply
// asked for its error (answer.error()) is not what it answered.
[[nodiscard]] bool passesBookText(const QString &call) {
    static const QRegularExpression names(
        u"\\b(?:\\w*[Tt]itle\\w*|authors?|quote\\w*|selection|selected\\w*|prompt|question|answer(?:Text)?(?!\\s*\\.)|passages?|"
        u"description|bookText|excerpt|transcript|plainText|toPlainText)\\b(?!\\s*::)"_s);
    return call.contains(names);
}

} // namespace

class ReportScrubTests : public QObject {
    Q_OBJECT

private slots:
    void theCorpusComesOutClean_data() {
        QTest::addColumn<QString>("message");
        for (const QString &message : corpus())
            QTest::newRow(qPrintable(message.left(60))) << message;
    }
    void theCorpusComesOutClean() {
        QFETCH(QString, message);
        const QString said = ReportScrub::text(message, place);
        QVERIFY2(found(said).isEmpty(), qPrintable(said));
        QVERIFY(!said.isEmpty()); // cleaned, not thrown away whole
        // Said once more, nothing changes: it is judged again on its way out.
        QCOMPARE(ReportScrub::text(said, place), said);
        // And clean without knowing anything of the computer.
        const QString unplaced = ReportScrub::text(message);
        QVERIFY2(found(unplaced).isEmpty(), qPrintable(unplaced));
    }

    void whatWentWrongStaysReadable_data() {
        QTest::addColumn<QString>("message");
        QTest::addColumn<QString>("said");
        QTest::newRow("a library's file") << u"Could not read /home/marieke/Boeken/De Vries/Zebra.epub: broken zip"_s
                                          << u"Could not read <library>/*.epub: broken zip"_s;
        QTest::newRow("a file at home") << u"~/Documents/diagnosis.pdf: permission denied"_s << u"~/*.pdf: permission denied"_s;
        QTest::newRow("home itself") << u"can't open /home/marieke/Zebra"_s << u"can't open ~"_s;
        QTest::newRow("a file elsewhere") << u"/srv/Zebra/Mira.cbz is damaged"_s << u"<path>/*.cbz is damaged"_s;
        QTest::newRow("a file by name") << u"Zebra.mobi is damaged"_s << u"*.mobi is damaged"_s;
        QTest::newRow("the engine's own") << u"qrc:/Reader.qml:120:5: TypeError: Cannot read property 'title' of undefined"_s
                                          << u"qrc:/Reader.qml:120:5: TypeError: Cannot read property <str> of undefined"_s;
        QTest::newRow("placeholders") << u"mail to a@example.org failed with 550"_s << u"mail to <email> failed with <num>"_s;
        QTest::newRow("an ISBN") << u"ISBN 9780441478125 not found"_s << u"… <isbn> not found"_s;
        QTest::newRow("a name in the message") << u"marieke can't write"_s << u"<user> can't write"_s;
        QTest::newRow("words left out") << u"The Name of the Wind could not be opened"_s << u"The … of the … could not be opened"_s;
    }
    void whatWentWrongStaysReadable() {
        QFETCH(QString, message);
        QFETCH(QString, said);
        QCOMPARE(ReportScrub::text(message, place), said);
    }

    void onlyOwnSourcesAreNamed() {
        QCOMPARE(ReportScrub::sourceFile(u"/home/x/omabook/src/library.cpp"_s), u"library.cpp"_s);
        QCOMPARE(ReportScrub::sourceFile(u"qrc:/Reader.qml"_s), u"Reader.qml"_s);
        QCOMPARE(ReportScrub::sourceFile(u"file:///home/x/.config/omabook/ui/Zebra.qml"_s), QString());
        QCOMPARE(ReportScrub::sourceFile(u"/home/x/plugins/Zebra.js"_s), QString());
        QCOMPARE(ReportScrub::plugin(u"storyteller"_s, place), u"storyteller"_s);
        QCOMPARE(ReportScrub::plugin(u"zebra"_s, place), u"other"_s);
        QCOMPARE(ReportScrub::plugin({}, place), QString());
    }

    void anEventFullOfPersonalDataIsSentClean() {
        const QByteArray sent = Reports::envelope(Reports::toJson(personalEvent(), place), u"00112233445566778899aabbccddeeff"_s,
                                                  QDateTime::currentDateTimeUtc());
        QVERIFY2(found(QString::fromUtf8(sent)).isEmpty(), qPrintable(found(QString::fromUtf8(sent)).join(u", "_s)));
    }

    // The allow-list: these fields, and no others.
    void onlyTheFieldsThereAreAreSent() {
        const QByteArray sent = Reports::envelope(Reports::toJson(personalEvent(), place), u"00112233445566778899aabbccddeeff"_s,
                                                  QDateTime::currentDateTimeUtc());
        const QList<QByteArray> lines = sent.split('\n');
        QCOMPARE(lines.size(), 4);
        const QJsonObject item = QJsonDocument::fromJson(lines.at(1)).object();
        QCOMPARE(item.value("length"_L1).toInteger(), lines.at(2).size());
        const QJsonObject event = QJsonDocument::fromJson(lines.at(2)).object();
        const QStringList allowed{u"breadcrumbs"_s, u"contexts"_s,   u"debug_meta"_s, u"environment"_s, u"event_id"_s,
                                  u"level"_s,       u"logentry"_s,   u"logger"_s,     u"platform"_s,    u"release"_s,
                                  u"sdk"_s,         u"stacktrace"_s, u"tags"_s,       u"timestamp"_s,   u"user"_s};
        QCOMPARE(event.keys(), allowed);
        // No address, no name of a person or a computer; the install's random id alone.
        const QJsonObject user = event.value("user"_L1).toObject();
        QCOMPARE(user.keys(), (QStringList{u"geo"_s, u"id"_s, u"ip_address"_s}));
        // A place that names none, so that Sentry looks none up from the sender (#325).
        QCOMPARE(user.value("geo"_L1).toObject(), (QJsonObject{{u"region"_s, u"withheld"_s}}));
        QVERIFY(user.value("ip_address"_L1).isNull());
        QCOMPARE(event.value("sdk"_L1)["settings"_L1]["infer_ip"_L1].toString(), u"never"_s);
        QCOMPARE(event.value("tags"_L1)["plugin"_L1].toString(), u"other"_s);
        QCOMPARE(event.value("contexts"_L1)["os"_L1]["kernel_version"_L1].toString(), QString());
        // A file of anyone's own is neither named nor its function.
        const QJsonArray frames = event.value("stacktrace"_L1)["frames"_L1].toArray();
        QCOMPARE(frames.size(), 1);
        QCOMPARE(frames.first()["filename"_L1].toString(), u"library.cpp"_s);
        // A plugin's crumbs say which, never what; a part not Omabook's own isn't there.
        for (const QJsonValue crumb : event.value("breadcrumbs"_L1)["values"_L1].toArray()) {
            QVERIFY(crumb["category"_L1] != u"Zebra"_s);
            if (crumb["category"_L1] == u"plugins"_s) {
                QVERIFY(!crumb.toObject().contains("message"_L1));
                QCOMPARE(crumb["data"_L1]["plugin"_L1].toString(), u"storyteller"_s);
            }
        }
    }

    void aPluginsOwnWordsAreNeverAnEventsMessage() {
        Reports::Event event = personalEvent();
        event.category = u"plugins"_s;
        event.message = u"could not open the file"_s;
        QVERIFY(!Reports::toJson(event, place).contains("logentry"_L1));
    }

    void anExceptionsWordsAreNeverSent() {
        Reports::Event event = personalEvent();
        event.exception = u"std::runtime_error"_s;
        event.message.clear();
        const QJsonValue thrown = Reports::toJson(event, place).value("exception"_L1)["values"_L1][0];
        QCOMPARE(thrown["type"_L1].toString(), u"std::runtime_error"_s);
        QVERIFY(thrown["value"_L1].isUndefined());
    }

    // Sentry's own example for an ELF file's build id.
    void aBuildIdGivesSentrysDebugId() {
        QCOMPARE(Reports::debugId(u"f1c3bcc0279865fe3058404b2831d9e64135386c"_s), u"c0bcc3f1-9827-fe65-3058-404b2831d9e6"_s);
        QCOMPARE(Reports::debugId({}), QString());
    }

    void aLogCallThatPassesBookTextIsSeen() {
        QVERIFY(passesBookText(logCalls(u"qCWarning(lcLibrary) << \"x\" << book.meta.title;"_s).value(0)));
        QVERIFY(passesBookText(logCalls(u"qWarning(\"%s\", qPrintable(m_question));\nqWarning() << prompt;"_s).value(1)));
        QVERIFY(!passesBookText(logCalls(u"qCWarning(lcLibrary) << \"the title; the answer\" << code;"_s).value(0)));
        QVERIFY(!passesBookText(u"qCWarning(lcSync) << answer.error()"_s));
        QVERIFY(logCalls(u"// qCInfo(lcAi) << prompt;"_s).isEmpty());
    }

    // The scrubber takes a title out of a report, as the corpus shows; this keeps
    // one from being logged to begin with. The log says what happened, how big
    // and how long: never a book's text, a question or an answer.
    void noNewLogCallPassesBookText() {
        // Those there were when reports came in, each a title in a message of the
        // local log, which a report leaves out word by word. Add none.
        const QStringList known{u"folio.cpp"_s, u"hubwork.cpp"_s, u"hubwork.cpp"_s, u"hubwork.cpp"_s};
        QStringList found;
        QDirIterator sources(QStringLiteral(OMABOOK_SOURCES), {u"*.cpp"_s, u"*.h"_s}, QDir::Files);
        int read = 0;
        while (sources.hasNext()) {
            QFile file(sources.next());
            QVERIFY(file.open(QIODevice::ReadOnly));
            ++read;
            for (const QString &call : logCalls(QString::fromUtf8(file.readAll())))
                if (passesBookText(call))
                    found << sources.fileName() + u": "_s + call;
        }
        QVERIFY(read > 100);
        QStringList allowed = known;
        QStringList added;
        for (const QString &call : std::as_const(found))
            if (!allowed.removeOne(call.section(u':', 0, 0)))
                added << call;
        QVERIFY2(added.isEmpty(), qPrintable(u"A log call passes book text, which no log or report may hold:\n"_s + added.join(u'\n')));
    }
};

QTEST_GUILESS_MAIN(ReportScrubTests)
#include "reportscrub_tests.moc"
