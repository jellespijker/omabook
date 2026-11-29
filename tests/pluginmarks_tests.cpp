// The words a plugin marks in a book (#313): where they are found in a
// section's text, what is kept of them and where, and `omabook.marks` as a
// script has it.

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>

#include "fixtures.h"
#include "library.h"
#include "pluginmarkmatch.h"
#include "pluginmarks.h"
#include "plugintools.h"
#include "scriptplugin.h"
#include "settings.h"
#include "spaces.h"

namespace {

using PluginMarks::Mark;

// What each place of the marks in a text holds, as it is written there.
QStringList found(const QString &text, const QList<Mark> &marks) {
    QStringList words;
    for (const PluginMarkMatch::Found &one : PluginMarkMatch::find(text, marks))
        words << text.mid(one.start, one.length);
    return words;
}

Mark mark(const QString &text, const QString &before = {}, const QString &after = {}) { return {text, "said", before, after}; }

const QByteArray script = R"js(
function set(book, section, marks) { return omabook.marks.set(book, section, marks); }
function list(book, section) { return omabook.marks.list(book, section); }
function clear(book) { if (book === 0) omabook.marks.clear(); else omabook.marks.clear(book); return true; }
function text(book, section) { return omabook.library.text(book, section); }
)js";

struct Bench {
    QTemporaryDir dir;
    Library library{dir.filePath("Library")};
    Settings settings{dir.filePath("config.json")};
    QString plugins = dir.filePath("plugins");
    qint64 book = 0, other = 0, pdf = 0;

    Bench() {
        QVERIFY(library.open());
        const QList<Fixtures::Chapter> chapters{{"One", "<p>The tower was a hundred feet high, 5.5 feet wide and 1,000 miles away.</p>"},
                                                {"Two", "<p>A hundred feet of rope.</p>"}};
        QVERIFY(Fixtures::chapteredEpub(dir.filePath("tower.epub"), "The Tower", chapters));
        QVERIFY(Fixtures::chapteredEpub(dir.filePath("well.epub"), "The Well", {{"One", "<p>A hundred feet down.</p>"}}));
        QVERIFY(Fixtures::pdf(dir.filePath("plan.pdf"), "The Plan", {"A hundred feet."}));
        book = library.add(dir.filePath("tower.epub")).id;
        other = library.add(dir.filePath("well.epub")).id;
        pdf = library.add(dir.filePath("plan.pdf")).id;
        QVERIFY(book > 0 && other > 0 && pdf > 0);
    }

    std::unique_ptr<ScriptPlugin> plugin(const QString &id) {
        const QString folder = plugins + "/" + id;
        if (!QDir().mkpath(folder) || !Fixtures::write(folder + "/plugin.json", R"({"name": "Units", "script": "main.js"})")
            || !Fixtures::write(folder + "/main.js", script))
            return nullptr;
        ScriptServices services;
        services.settings = &settings;
        services.library = [this] { return &library; };
        auto made = std::make_unique<ScriptPlugin>(ScriptManifest::read(folder), services);
        QString problem;
        if (!made->load(&problem))
            return nullptr;
        return made;
    }

    PluginMarks::Place place(const QString &id, qint64 number) const { return {plugins, id, Spaces::bookId(library, number)}; }
};

QJsonValue call(ScriptPlugin &plugin, const QString &function, const QJsonArray &arguments, QString *problem = nullptr) {
    QString why;
    const QJsonValue answer = plugin.callNow(function, arguments, &why);
    if (problem)
        *problem = why;
    else if (!why.isEmpty())
        qWarning().noquote() << why;
    return answer;
}

QJsonObject given(const QString &text, const QString &tooltip) { return {{"text", text}, {"tooltip", tooltip}}; }

} // namespace

class PluginMarksTests : public QObject {
    Q_OBJECT

private slots:
    void numbersAreFoundWhole() {
        const QString text = "It was 5.5 feet wide, 25 feet long, 5 feet deep and 1,000 miles (1 mile more) away.";
        QCOMPARE(found(text, {mark("5.5 feet")}), QStringList{"5.5 feet"});
        QCOMPARE(found(text, {mark("1,000 miles")}), QStringList{"1,000 miles"});
        // Not the 5 of 5.5, nor of 25.
        QCOMPARE(found(text, {mark("5 feet")}), QStringList{"5 feet"});
        QCOMPARE(PluginMarkMatch::find(text, QList<Mark>{mark("5 feet")}).first().start, text.indexOf(" 5 feet") + 1);
        QCOMPARE(found(text, {mark("1")}), QStringList{"1"});
        QCOMPARE(found(text, {mark("000 miles")}), QStringList());
        QCOMPARE(found(text, {mark("feet")}).size(), 3);
        QCOMPARE(found(text, {mark("eet")}), QStringList());
        QCOMPARE(found("Pay $5 now, not $50.", {mark("$5")}), QStringList{"$5"});
    }

    void softHyphensAndWhiteSpaceDontCount() {
        const QString shown = QString::fromUtf8("a hun­dred feet, and a hundred\nfeet, and a  hundred   feet");
        QCOMPARE(found(shown, {mark("a hundred feet")}),
                 (QStringList{QString::fromUtf8("a hun­dred feet"), QString::fromUtf8("a hundred\nfeet"),
                              QString::fromUtf8("a  hundred   feet")}));
        // And in what the plugin gives.
        QCOMPARE(found("a hundred feet", {mark(QString::fromUtf8(" a hun­dred  feet "))}), QStringList{"a hundred feet"});
        QCOMPARE(found("A Hundred Feet", {mark("a hundred feet")}), QStringList());
    }

    void neighboursPickAPlace() {
        const QString text = "He fell a hundred feet. She climbed, a hundred feet; then a hundred feet more.";
        const auto where = [&text](const Mark &one) {
            QList<qsizetype> starts;
            for (const PluginMarkMatch::Found &at : PluginMarkMatch::find(text, QList<Mark>{one}))
                starts << at.start;
            return starts;
        };
        const qsizetype first = text.indexOf("a hundred"), second = text.indexOf("a hundred", first + 1),
                        third = text.indexOf("a hundred", second + 1);
        QCOMPARE(where(mark("a hundred feet")), (QList<qsizetype>{first, second, third}));
        QCOMPARE(where(mark("a hundred feet", "fell")), QList<qsizetype>{first});
        // Whatever stands between them.
        QCOMPARE(where(mark("a hundred feet", "She climbed")), QList<qsizetype>{second});
        QCOMPARE(where(mark("a hundred feet", {}, "then a")), QList<qsizetype>{second});
        QCOMPARE(where(mark("a hundred feet", "then", "more.")), QList<qsizetype>{third});
        // Whole words, and both sides.
        QCOMPARE(where(mark("a hundred feet", "ell")), QList<qsizetype>());
        QCOMPARE(where(mark("a hundred feet", "fell", "more")), QList<qsizetype>());
        // A neighbour without a word stands there as it is.
        QCOMPARE(where(mark("a hundred feet", {}, ";")), QList<qsizetype>{second});
    }

    void theLimitsHold() {
        QList<Mark> many;
        for (int i = 0; i < 2100; ++i)
            many << mark("word" + QString::number(i));
        QCOMPARE(PluginMarks::kept(many).size(), PluginMarks::maxMarks);
        // The pair at the cut is not halved.
        const QString emoji = QString::fromUtf8("\U0001F600");
        const QList<Mark> kept = PluginMarks::kept({{"a", QString(499, 'x') + emoji, QString(300, 'b') + " near", {}},
                                                    {"b", QString(600, 'y'), {}, {}},
                                                    {"", "no words", {}, {}},
                                                    {"c", "  ", {}, {}},
                                                    {QString(501, 'w'), "too long", {}, {}},
                                                    {"b", "said twice", {}, {}}});
        QCOMPARE(kept.size(), 2);
        QCOMPARE(kept.at(0).tooltip, QString(499, 'x'));
        QCOMPARE(kept.at(0).before.size(), PluginMarks::maxNeighbours);
        QVERIFY(kept.at(0).before.endsWith(" near"));
        QCOMPARE(kept.at(1).tooltip.size(), PluginMarks::maxTooltip);
    }

    void aScriptMarksListsAndClears() {
        Bench bench;
        auto units = bench.plugin("units"), words = bench.plugin("words");
        QVERIFY(units && words);
        QSignalSpy marked(units.get(), &ScriptPlugin::marksChanged);
        // The words as library.text gives them.
        QVERIFY(call(*units, "text", {bench.book, 0}).toString().contains("5.5 feet"));
        const QJsonArray marks{given("a hundred feet", "about 30 metres"), given("5.5 feet", "about 1.7 metres"),
                               given("1,000 miles", "about 1,609 km"), given("a mile", "")};
        QCOMPARE(call(*units, "set", {bench.book, 0, marks}).toInt(), 3);
        QCOMPARE(marked.size(), 1);
        QJsonArray listed = call(*units, "list", {bench.book, 0}).toArray();
        QCOMPARE(listed.size(), 3);
        for (const auto &one : std::as_const(listed))
            QCOMPARE(one.toObject().value("places").toInt(), 1);
        QCOMPARE(listed.at(1).toObject().value("tooltip").toString(), QString("about 1.7 metres"));
        QCOMPARE(listed.at(1).toObject().value("before").toString(), QString());

        // A section is replaced whole; others, other books and other plugins keep theirs.
        QCOMPARE(call(*units, "set", {bench.book, 1, QJsonArray{given("hundred feet", "30 m")}}).toInt(), 1);
        QCOMPARE(call(*units, "set", {bench.other, 0, QJsonArray{given("hundred feet", "30 m")}}).toInt(), 1);
        QCOMPARE(call(*words, "set", {bench.book, 0, QJsonArray{given("tower", "a tall house")}}).toInt(), 1);
        QCOMPARE(call(*units, "set", {bench.book, 0, QJsonArray{given("nowhere here", "none")}}).toInt(), 1);
        listed = call(*units, "list", {bench.book, 0}).toArray();
        QCOMPARE(listed.size(), 1);
        QCOMPARE(listed.at(0).toObject().value("places").toInt(), 0);
        QCOMPARE(call(*units, "list", {bench.book, 1}).toArray().size(), 1);
        QCOMPARE(call(*words, "list", {bench.book, 0}).toArray().size(), 1);

        // Kept beside the plugins, not in the plugin's folder, which travels.
        QVERIFY(QDir(bench.plugins + "/.marks/units").exists());
        QVERIFY(!QDir(bench.plugins + "/units/data").exists());

        // None take a section's away; clear a book's; clear every book's.
        QCOMPARE(call(*units, "set", {bench.book, 0, QJsonArray()}).toInt(), 0);
        QVERIFY(call(*units, "list", {bench.book, 0}).toArray().isEmpty());
        QVERIFY(call(*units, "clear", {bench.book}).toBool());
        QVERIFY(call(*units, "list", {bench.book, 1}).toArray().isEmpty());
        QCOMPARE(call(*units, "list", {bench.other, 0}).toArray().size(), 1);
        QVERIFY(call(*units, "clear", {0}).toBool());
        QVERIFY(call(*units, "list", {bench.other, 0}).toArray().isEmpty());
        QCOMPARE(call(*words, "list", {bench.book, 0}).toArray().size(), 1);
    }

    void whatCantBeMarkedIsSaid() {
        Bench bench;
        auto units = bench.plugin("units");
        QVERIFY(units);
        const QJsonArray marks{given("hundred feet", "30 m")};
        QString problem;
        const auto refused = [&](const QJsonArray &arguments, const QString &why) {
            call(*units, "set", arguments, &problem);
            return problem.contains(why);
        };
        QVERIFY2(refused({999, 0, marks}, "There is no book 999"), qPrintable(problem));
        QVERIFY2(refused({bench.book, 2, marks}, "sections 0 to 1"), qPrintable(problem));
        QVERIFY2(refused({bench.book, -1, marks}, "whole number"), qPrintable(problem));
        QVERIFY2(refused({bench.book, 0, "feet"}, "a list of marks"), qPrintable(problem));
        QVERIFY2(refused({bench.book, 0, QJsonArray{QJsonObject{{"text", "feet"}}}}, "Mark 0"), qPrintable(problem));
        QVERIFY2(refused({bench.book, 0, QJsonArray{QJsonObject{{"text", "feet"}, {"tooltip", "m"}, {"before", 3}}}}, "Mark 0"),
                 qPrintable(problem));
        // A PDF is not marked.
        QCOMPARE(call(*units, "set", {bench.pdf, 0, marks}).toInt(-1), 0);
        QVERIFY(!QDir(bench.plugins + "/.marks").exists());
    }

    void aRemovedPluginsMarksGo() {
        Bench bench;
        auto units = bench.plugin("units"), words = bench.plugin("words");
        QVERIFY(units && words);
        const QJsonArray marks{given("hundred feet", "30 m")};
        QCOMPARE(call(*units, "set", {bench.book, 0, marks}).toInt(), 1);
        QCOMPARE(call(*words, "set", {bench.book, 0, marks}).toInt(), 1);
        units.reset();
        const QJsonObject removed = PluginTools::remove({bench.plugins, &bench.settings, {}}, "units");
        QVERIFY2(removed.value("error").toString().isEmpty(), qPrintable(removed.value("error").toString()));
        QVERIFY(PluginMarks::read(bench.place("units", bench.book), 0).isEmpty());
        QVERIFY(!QDir(bench.plugins + "/.marks/units").exists());
        // One whose folder was taken away by hand loses them when next looked at.
        words.reset();
        QVERIFY(QDir(bench.plugins + "/words").removeRecursively());
        QVERIFY(PluginMarks::marking(bench.plugins).isEmpty());
        QVERIFY(!QDir(bench.plugins + "/.marks/words").exists());
    }
};

QTEST_MAIN(PluginMarksTests)
#include "pluginmarks_tests.moc"
