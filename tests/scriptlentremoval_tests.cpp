// A script plugin removing a book of its own that has a paper copy lent out
// (#405): refused with the loan named, as the command line and the window
// are (#404), unless the plugin says to go ahead; the loan stays either way.
// The days are all given: no test here asks what day it is.

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "fixtures.h"
#include "library.h"
#include "loans.h"
#include "papercopies.h"
#include "scriptplugins.h"
#include "settings.h"

namespace {

// A plugin that makes a book and removes it, as it is told to.
const QByteArray keeper = R"js(
function make(title) {
    omabook.files.write("data/story.txt", "CHAPTER 1\n\nA story told by a plugin, at some length, as stories go.\n");
    return omabook.library.create({title: title, authors: ["Tess Teller"]}, "data/story.txt").id;
}
function drop(id, options) {
    try { return options === undefined ? omabook.library.remove(id) : omabook.library.remove(id, options); }
    catch (error) { return "threw: " + error.message; }
}
)js";

// The plugin's book, given a paper copy: the person bought it printed too.
struct Bench {
    QTemporaryDir dir;
    Settings settings{dir.filePath("config.json")};
    Library library{dir.filePath("Library")};
    QString folder = dir.filePath("plugins");
    std::unique_ptr<ScriptPlugins> plugins;
    qint64 book = 0, copy = 0;

    Bench() {
        library.open();
        const QString path = folder + "/keeper";
        QDir().mkpath(path);
        const QJsonObject manifest{{"name", "keeper"},
                                   {"version", "1.0"},
                                   {"description", "A test plugin."},
                                   {"script", "main.js"},
                                   {"permissions", QJsonArray{"files"}}};
        Fixtures::write(path + "/plugin.json", QJsonDocument(manifest).toJson());
        Fixtures::write(path + "/main.js", keeper);
        ScriptServices services;
        services.settings = &settings;
        services.library = [this] { return &library; };
        plugins = std::make_unique<ScriptPlugins>(services, folder, nullptr, false);
        book = call("make", {"The Tale"}).toInteger();
        const auto added = PaperCopies::add(library, book);
        if (!added)
            qFatal("no paper copy");
        copy = added->id;
    }

    // What the plugin's function answered.
    QJsonValue call(const QString &function, const QJsonArray &arguments) {
        QString problem;
        const QJsonValue answer = plugins->plugin("keeper")->callNow(function, arguments, &problem);
        return problem.isEmpty() ? answer : QJsonValue("failed: " + problem);
    }
    void lend(const QString &borrower, const QDate &on) {
        if (!Loans::lend(library, {.copy = copy, .borrower = borrower, .lent = on, .note = {}, .due = {}}))
            qFatal("not lent");
    }
    // The loans still out: the bench lends no other book.
    [[nodiscard]] QList<Loan> open() const { return Loans::out(Loans::all(library)); }
};

} // namespace

class ScriptLentRemovalTests : public QObject {
    Q_OBJECT

private slots:
    // Its copy out, the plugin's book stays, and the plugin is told who has
    // it; told to go ahead, it goes, and the loan stays open in the history.
    void aPluginRemovesALentBookOnlyWhenToldTo() {
        Bench bench;
        QVERIFY(bench.book > 0);
        bench.lend("Peter", QDate(2026, 3, 2));

        const QString refused = bench.call("drop", {bench.book}).toString();
        QVERIFY2(refused.startsWith("threw: ") && refused.contains("The Tale") && refused.contains(QString("copy %1").arg(bench.copy))
                     && refused.contains("to Peter since 2026-03-02"),
                 qPrintable(refused));
        QVERIFY(bench.library.book(bench.book).has_value());

        QCOMPARE(bench.call("drop", {bench.book, QJsonObject{{"lent", true}}}), QJsonValue(true));
        QVERIFY(!bench.library.book(bench.book).has_value());
        QCOMPARE(bench.open().size(), 1);
        QCOMPARE(bench.open().first().borrower, QString("Peter"));
        QVERIFY(!bench.open().first().copyHere);
    }

    // Nothing out, nothing is asked: the book goes as it always did, and
    // once the copy is back the same is true.
    void aBookWithNothingOutIsRemovedAsBefore() {
        Bench bench;
        bench.lend("Peter", QDate(2026, 3, 2));
        const Loan loan = bench.open().first();
        QVERIFY(Loans::takeBack(bench.library, loan.id, QDate(2026, 3, 9)));
        QCOMPARE(bench.call("drop", {bench.book}), QJsonValue(true));
        QVERIFY(!bench.library.book(bench.book).has_value());
    }
};

QTEST_MAIN(ScriptLentRemovalTests)
#include "scriptlentremoval_tests.moc"
