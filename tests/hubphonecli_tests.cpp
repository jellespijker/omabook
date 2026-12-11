// A phone's key for the hub's page, made and revoked from the command line and
// by an agent's tools (#390): `omabook hub phone` asks the hub, as the other
// `omabook hub` commands do, and prints the address a phone opens, with a QR
// code of it; `hub_phone_key` makes the key anew or, with `revoke`, takes it
// away, after which the page opens no more.
//
// The hub's daemon is this build's omabook, `omabook hub run`, in a home of the
// test's own (hubreal.h), serving phones on this computer only; the command
// and the MCP server run on the hub itself, so they ask its daemon's socket.

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QScopeGuard>
#include <QtTest>

#include "fakedevice.h"
#include "fixtures.h"
#include "hubreal.h"
#include "mcpharness.h"

using McpHarness::Machine;
using McpHarness::Server;
using namespace Qt::StringLiterals;

class HubPhoneCliTests : public QObject {
    Q_OBJECT

private slots:
    void theOwnerMakesAndRevokesThePhonesKey() {
        Machine machine;
        const QString hub = machine.dir.filePath(u"hub"_s);
        const quint16 port = HubReal::freePort();
        QVERIFY(port > 0);
        QVERIFY(QDir().mkpath(hub + u"/state/omabook-hub"_s));
        QVERIFY(Fixtures::write(hub + u"/state/omabook-hub/config.json"_s,
                                QJsonDocument(QJsonObject{{"devices", QJsonObject{{"serve", "localhost"}, {"port", port}}}}).toJson()));
        QProcess daemon;
        const QString started = HubReal::startDaemon(daemon, hub);
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const auto stopped = qScopeGuard([&daemon] { HubReal::stop(daemon); });
        // On the hub: the command and the tools ask its daemon.
        machine.more.insert(u"XDG_STATE_HOME"_s, hub + u"/state"_s);
        machine.more.insert(u"XDG_RUNTIME_DIR"_s, hub + u"/runtime"_s);

        Machine::Ran asked = machine.omabook({u"hub"_s, u"phone"_s});
        QVERIFY2(asked.code == 0, qPrintable(asked.errors));
        QVERIFY2(asked.output.contains(u"--new-key"_s), qPrintable(asked.output));

        Server server(machine);
        const QJsonObject made = server.data(u"hub_phone_key"_s);
        QVERIFY2(made.value("key"_L1).toBool(), qPrintable(server.noise().join(u'\n')));
        const QString url = made.value("url"_L1).toString();
        QVERIFY2(url.startsWith(u"http://127.0.0.1:%1/phone/"_s.arg(port)), qPrintable(url));
        QCOMPARE(FakeDevice::ask("GET", QUrl(url)).status, 200);
        QCOMPARE(server.data(u"hub_phone"_s).value("url"_L1).toString(), url);

        // The person is shown the address, and a code of it for the phone's camera.
        asked = machine.omabook({u"hub"_s, u"phone"_s});
        QVERIFY2(asked.code == 0, qPrintable(asked.errors));
        QVERIFY2(asked.output.contains(url) && asked.output.contains(u"█"_s) && asked.output.contains(u"--revoke"_s),
                 qPrintable(asked.output));

        // Made anew, the address before opens nothing.
        asked = machine.omabook({u"hub"_s, u"phone"_s, u"--new-key"_s, u"--json"_s});
        QVERIFY2(asked.code == 0, qPrintable(asked.errors));
        const QString anew = QJsonDocument::fromJson(asked.output.toUtf8()).object().value("url"_L1).toString();
        QVERIFY2(!anew.isEmpty() && anew != url, qPrintable(asked.output));
        QCOMPARE(FakeDevice::ask("GET", QUrl(url)).status, 403);
        QCOMPARE(FakeDevice::ask("GET", QUrl(anew)).status, 200);

        const QJsonObject revoked = server.data(u"hub_phone_key"_s, {{"revoke", true}});
        QVERIFY2(!revoked.value("key"_L1).toBool(), qPrintable(server.noise().join(u'\n')));
        QVERIFY(revoked.value("url"_L1).toString().isEmpty());
        QCOMPARE(FakeDevice::ask("GET", QUrl(anew)).status, 403);
        QVERIFY(!server.data(u"hub_phone"_s).value("key"_L1).toBool());
    }
};

QTEST_GUILESS_MAIN(HubPhoneCliTests)
#include "hubphonecli_tests.moc"
