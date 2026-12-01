// What the script plugins have been told of, kept between runs (#362 moved it
// into its own part): the highest book number of each library.

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "fixtures.h"
#include "scriptseen.h"

using namespace Qt::StringLiterals;

class ScriptSeenTests : public QObject {
    Q_OBJECT

private slots:
    void eachLibraryIsRememberedBesideTheOthers() {
        QTemporaryDir plugins;
        const ScriptSeen seen(plugins.path());
        QVERIFY(!seen.upTo(u"/first"_s));
        seen.record(u"/first"_s, 7);
        seen.record(u"/second"_s, 0);
        QCOMPARE(ScriptSeen(plugins.path()).upTo(u"/first"_s), std::optional<qint64>(7));
        QCOMPARE(ScriptSeen(plugins.path()).upTo(u"/second"_s), std::optional<qint64>(0));
    }

    void whatElseTheFileHoldsIsKept() {
        QTemporaryDir plugins;
        const QString file = plugins.filePath(u".state.json"_s);
        QVERIFY(Fixtures::write(file, R"({"other": true, "seen": {"/first": 3}})"));
        ScriptSeen(plugins.path()).record(u"/first"_s, 4);
        QFile kept(file);
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QVERIFY(kept.readAll().contains(R"("other":true)"));
    }

    void nothingIsMadeWhereThereIsNoPluginsFolder() {
        QTemporaryDir dir;
        const QString folder = dir.filePath(u"plugins"_s);
        ScriptSeen(folder).record(u"/first"_s, 1);
        QVERIFY(!QFile::exists(folder));
    }
};

QTEST_GUILESS_MAIN(ScriptSeenTests)
#include "scriptseen_tests.moc"
