// A hub's observers (#335, ADR 0019): each an ssh key the owner adds from a
// linked computer, that runs nothing but `omabook hub observe`, which answers
// the hub's report (hubreport_tests has what is in it) and takes nothing but
// the id of the cover the observer has already. The security boundary, case by
// case: a key's one role, the line written for it, who may add one, what the
// command reads, how many are answered, what the hub's image lets through, and
// what is left of a removed one.
//
// Nothing here touches the person's own ~/.ssh: every home is a temporary
// folder (hubreal.h). The tests with a real sshd start one of their own on
// this computer, and are skipped where there is none.

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>
#include <array>
#include <memory>
#include <optional>
#include <tuple>
#include <unistd.h>
#include <utility>
#include <vector>

#include "fixtures.h"
#include "hubcomputers.h"
#include "hubkeeper.h"
#include "hublinks.h"
#include "hubobserve.h"
#include "hubobservers.h"
#include "hubreal.h"
#include "hubrequests.h"
#include "hubsession.h"
#include "library.h"
#include "log.h"
#include "person.h"
#include "sshkey.h"

using Fixtures::whyNot;
using namespace HubReal;
using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QJsonObject object(const QByteArray &line) { return QJsonDocument::fromJson(line).object(); }

[[nodiscard]] QString errorOf(const QJsonObject &line) { return line.value("error"_L1).toObject().value("code"_L1).toString(); }

[[nodiscard]] QByteArray read(const QString &file) {
    QFile opened(file);
    return opened.open(QIODevice::ReadOnly) ? opened.readAll() : QByteArray();
}

// A hub in a folder of its own, with the owner's laptop linked, and keys to
// give observers.
struct Hub {
    QTemporaryDir dir;
    QString state = dir.filePath(u"state"_s);
    QString keys = dir.filePath(u"home/.ssh/authorized_keys"_s);
    HubComputers computers{state, keys, {u"/usr/bin/omabook"_s}};
    HubObservers observers = computers.observers();
    std::expected<Person, QString> person = Person::generate();
    QString laptop; // its key's fingerprint

    // A new ed25519 key's public line, "ssh-ed25519 AAAA...".
    [[nodiscard]] QString key(const QString &name) const {
        const auto made = SshKey::generate(dir.filePath(name), name);
        return made ? SshKey::line(*made) : QString();
    }

    [[nodiscard]] std::expected<HubComputers::Computer, Failure> link(const QString &name, const QString &line) {
        return computers.link(asking(name, line, *person));
    }

    [[nodiscard]] bool linkLaptop() {
        if (!person)
            return false;
        const auto linked = link(u"laptop"_s, key(u"laptop"_s));
        laptop = linked ? linked->fingerprint : QString();
        return linked.has_value();
    }

    [[nodiscard]] std::expected<HubObservers::Observer, Failure> observe(const QString &line, bool titles = false) {
        return observers.add({.key = line, .library = u"home"_s, .titles = titles});
    }

    [[nodiscard]] QStringList lines() const { return QString::fromUtf8(read(keys)).split('\n', Qt::SkipEmptyParts); }
};

// A daemon's socket that answers each line with `answer`, or never when empty.
struct FakeDaemon {
    QTemporaryDir dir;
    QString socket = dir.filePath(u"socket"_s);
    QLocalServer server;
    QByteArray answer;
    QByteArrayList asked;

    [[nodiscard]] bool listen() {
        QObject::connect(&server, &QLocalServer::newConnection, &server, [this] {
            QLocalSocket *one = server.nextPendingConnection();
            QObject::connect(one, &QLocalSocket::readyRead, one, [this, one] {
                asked << one->readAll();
                if (!answer.isEmpty())
                    one->write(answer + '\n');
            });
        });
        return server.listen(socket);
    }
};

// This build's omabook, as a key's line names it.
[[nodiscard]] QString binary() { return QFileInfo(QString::fromLatin1(OMABOOK_BINARY)).canonicalFilePath(); }

// A hub's home for the binary: what `omabook hub observe` finds there.
struct HubHome {
    QTemporaryDir dir;
    QString home = dir.filePath(u"home"_s);
    HubObservers observers{home + u"/state/omabook-hub"_s, home + u"/.ssh/authorized_keys"_s, {binary()}};
    QString fingerprint;

    [[nodiscard]] bool add() {
        const auto key = SshKey::generate(dir.filePath(u"observer"_s), u"observer"_s);
        if (!key)
            return false;
        fingerprint = SshKey::fingerprint(*key);
        return observers.add({.key = SshKey::line(*key), .library = u"home"_s, .titles = false}).has_value();
    }

    // The forced command as sshd runs it, with `input`, and `more` in its environment.
    [[nodiscard]] std::pair<int, QJsonObject> observe(const QByteArray &input, const QList<std::pair<QString, QString>> &more = {},
                                                      const QString &as = {}) const {
        QProcessEnvironment environment = homeAt(home, qEnvironmentVariable("PATH"));
        environment.remove(u"SSH_ORIGINAL_COMMAND"_s);
        environment.remove(u"SSH_TTY"_s);
        for (const auto &[name, value] : more)
            environment.insert(name, value);
        QProcess process;
        process.setProcessEnvironment(environment);
        process.start(binary(), {u"hub"_s, u"observe"_s, u"--key"_s, as.isEmpty() ? fingerprint : as});
        process.write(input);
        process.closeWriteChannel();
        if (!process.waitForFinished(60000))
            return {-1, {}};
        const QByteArray printed = process.readAllStandardOutput().trimmed();
        // One line, and nothing on standard error, which ssh would carry back.
        if (printed.contains('\n') || !process.readAllStandardError().isEmpty())
            return {-2, {}};
        return {process.exitCode(), object(printed)};
    }
};

[[nodiscard]] QStringList librariesUnder(const QString &folder) {
    QStringList found;
    QDirIterator files(folder, {u"omabook.db"_s}, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (files.hasNext())
        found << files.next();
    return found;
}

} // namespace

class HubObserverTests : public QObject {
    Q_OBJECT

private slots:
    void theKeyIsTakenAsItsTypeAndBase64Alone_data() {
        QTest::addColumn<QString>("given"); // %1 is a good key
        for (const auto &[name, given] : std::initializer_list<std::pair<const char *, const char *>>{
                 {"options before it", "command=\"sh\" %1"},
                 {"an option's word", "no-pty %1"},
                 {"restrict itself", "restrict %1"},
                 {"a comment", "%1 homeassistant@house"},
                 {"a comment with quotes", "%1 \" command=\"sh"},
                 {"a newline after it", "%1\n"},
                 {"a second line", "%1\n%1"},
                 {"a line of options after it", "%1\ncommand=\"sh\" x"},
                 {"a carriage return", "%1\r"},
                 {"a tab", "%1\tx"},
                 {"a space before it", " %1"},
                 {"a space after it", "%1 "},
                 {"two spaces in it", "ssh-ed25519  AAAAC3NzaC1lZDI1NTE5AAAAIBbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"},
                 {"a Unicode line separator", "%1\xe2\x80\xa8"},
                 {"another type", "ssh-rsa AAAAB3NzaC1yc2EAAAADAQAB"},
                 {"a certificate", "ssh-ed25519-cert-v01@openssh.com AAAA"},
                 {"nothing", ""}})
            QTest::newRow(name) << QString::fromUtf8(given);
    }
    void theKeyIsTakenAsItsTypeAndBase64Alone() {
        QFETCH(QString, given);
        Hub hub;
        const QString good = hub.key(u"ha"_s);
        QVERIFY(!good.isEmpty());
        const auto refused = hub.observe(QString(given).replace(u"%1"_s, good));
        QVERIFY(!refused);
        QCOMPARE(refused.error().code(), Failure::Code::HubBadObserverKey);
        QVERIFY(!QFileInfo::exists(hub.keys));
        QVERIFY(hub.observers.observers().isEmpty());
    }

    void theLineWrittenIsRestrictedAndHoldsNothingElse() {
        Hub hub;
        const QString line = hub.key(u"ha"_s);
        const auto added = hub.observe(line);
        QVERIFY2(added, qPrintable(whyNot(added)));
        QCOMPARE(hub.lines(),
                 QStringList{u"restrict,command=\"'/usr/bin/omabook' hub observe --key '%1'\" %2"_s.arg(added->fingerprint, line)});
        QCOMPARE(QFile::permissions(hub.keys) & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther),
                 QFile::Permissions());
        // A program the line can't hold writes nothing.
        HubObservers odd(hub.state, hub.keys, {u"/opt/a'b/omabook"_s});
        QCOMPARE(odd.add({.key = hub.key(u"other"_s), .library = u"home"_s}).error().code(), Failure::Code::HubKeysUnwritable);
        QCOMPARE(hub.lines().size(), 1);
    }

    void aComputersKeyIsNoObservers() {
        Hub hub;
        QVERIFY(hub.linkLaptop());
        const QString laptops = hub.computers.computers().first().key;
        const QStringList before = hub.lines();
        const auto refused = hub.observe(laptops);
        QVERIFY(!refused);
        QCOMPARE(refused.error().code(), Failure::Code::HubKeyHasRole);
        QCOMPARE(hub.lines(), before);
        // Nor when its line is gone and the hub's record of it is left.
        QVERIFY(QFile::remove(hub.keys));
        QCOMPARE(hub.observe(laptops).error().code(), Failure::Code::HubKeyHasRole);
        // Nor when the record is gone and the line is left.
        const QString desktop = hub.key(u"desktop"_s);
        QVERIFY(hub.link(u"desktop"_s, desktop));
        QVERIFY(QFile::remove(hub.state + u"/computers.json"_s));
        QCOMPARE(hub.observe(desktop).error().code(), Failure::Code::HubKeyHasRole);
        QVERIFY(hub.observers.observers().isEmpty());
    }

    // The owner's own keys: the container's (OMABOOK_HUB_KEYS and /keys, which
    // its start writes to ~/ssh/admit_keys), and any line of the hub user's own,
    // which sshd might give a shell.
    void anOwnersKeyIsNoObservers_data() {
        QTest::addColumn<QString>("file");
        QTest::addColumn<QString>("before");
        QTest::newRow("the container's") << u"home/ssh/admit_keys"_s << u"restrict,command=\"/usr/lib/omabook-hub/admit\" "_s;
        QTest::newRow("a bare line") << u"home/.ssh/authorized_keys"_s << QString();
        QTest::newRow("authorized_keys2") << u"home/.ssh/authorized_keys2"_s << QString();
        QTest::newRow("a line that looks like an observer's") << u"home/.ssh/authorized_keys"_s << u"command=\"sh\" "_s;
        QTest::newRow("a commented line") << u"home/.ssh/authorized_keys"_s << u"# "_s;
    }
    void anOwnersKeyIsNoObservers() {
        QFETCH(QString, file);
        QFETCH(QString, before);
        Hub hub;
        const QString owners = hub.key(u"owner"_s);
        QVERIFY(QDir().mkpath(QFileInfo(hub.dir.filePath(file)).absolutePath()));
        const QByteArray written = (before + owners + u" me@laptop\n"_s).toUtf8();
        QVERIFY(Fixtures::write(hub.dir.filePath(file), written));
        const auto refused = hub.observe(owners);
        QVERIFY(!refused);
        QCOMPARE(refused.error().code(), Failure::Code::HubKeyHasRole);
        QCOMPARE(read(hub.dir.filePath(file)), written);
        QVERIFY(hub.observers.observers().isEmpty());
    }

    // What can't be looked at is not taken to be free.
    void aKeyFileThatCantBeReadRefusesEveryKey() {
        Hub hub;
        QVERIFY(QDir().mkpath(hub.dir.filePath(u"home/ssh/admit_keys"_s))); // a folder where the file belongs
        const auto refused = hub.observe(hub.key(u"ha"_s));
        QVERIFY(!refused);
        QCOMPARE(refused.error().code(), Failure::Code::HubKeysUnwritable);
        QVERIFY(!QFileInfo::exists(hub.keys));
    }

    void anObserversKeyIsNoComputers() {
        Hub hub;
        QVERIFY(hub.person);
        const QString line = hub.key(u"ha"_s);
        QVERIFY(hub.observe(line));
        const QStringList before = hub.lines();
        const auto refused = hub.link(u"sneaky"_s, line);
        QVERIFY(!refused);
        QCOMPARE(refused.error().code(), Failure::Code::HubKeyHasRole);
        QCOMPARE(hub.lines(), before);
        QVERIFY(hub.computers.computers().isEmpty());
        QVERIFY(hub.computers.owner().isEmpty());
        // With the record lost, its line still says what it is; with the line lost, the record does.
        QVERIFY(QFile::remove(hub.state + u"/observers.json"_s));
        QCOMPARE(hub.link(u"sneaky"_s, line).error().code(), Failure::Code::HubKeyHasRole);
        const QString other = hub.key(u"other"_s);
        QVERIFY(hub.observe(other));
        QVERIFY(QFile::remove(hub.keys));
        QCOMPARE(hub.link(u"sneaky"_s, other).error().code(), Failure::Code::HubKeyHasRole);
    }

    void addedAgainItChangesWhatItWasAddedWith() {
        Hub hub;
        const QString line = hub.key(u"ha"_s);
        QVERIFY(hub.observe(line, true));
        const auto again = hub.observe(line, false);
        QVERIFY2(again, qPrintable(whyNot(again)));
        QCOMPARE(hub.lines().size(), 1);
        QCOMPARE(hub.observers.observers().size(), 1);
        QVERIFY(!hub.observers.byFingerprint(again->fingerprint)->titles);
    }

    void observersAreNotComputers() {
        Hub hub;
        const auto added = hub.observe(hub.key(u"ha"_s));
        QVERIFY(added);
        // Added before any computer, it names no owner.
        QVERIFY(hub.computers.owner().isEmpty());
        QVERIFY(hub.computers.computers().isEmpty());
        QVERIFY(hub.linkLaptop());
        QCOMPARE(hub.computers.owner(), hub.person->id());
        QCOMPARE(hub.computers.computers().size(), 1);
        QVERIFY(!hub.computers.byFingerprint(added->fingerprint));
        QCOMPARE(hub.computers.unlink(added->fingerprint).error().code(), Failure::Code::HubNoSuchComputer);
        // A computer taken off takes no observer's line with it.
        QVERIFY(hub.computers.unlink(u"laptop"_s));
        QCOMPARE(hub.lines().size(), 1);
        QCOMPARE(hub.observers.observers().size(), 1);
        // And its key opens no session.
        HubSession session(hub.computers, added->fingerprint, [](const QByteArray &) { return QByteArray(R"({"ok": true})"); });
        const QJsonObject greeted = object(session.answer(hello.trimmed()));
        QVERIFY(!greeted.value("ok").toBool() && session.over());
        QCOMPARE(greeted.value("linked").toBool(true), false);
    }

    void removingTakesItsKeyAway() {
        Hub hub;
        QVERIFY(hub.linkLaptop());
        const QByteArray own = "ssh-ed25519 AAAAsomethingelse me@laptop\n";
        QVERIFY(Fixtures::write(hub.keys, read(hub.keys) + own));
        const auto added = hub.observe(hub.key(u"ha"_s));
        QVERIFY(added);
        QCOMPARE(hub.lines().size(), 3);
        QCOMPARE(hub.observers.remove(u"SHA256:nobody"_s).error().code(), Failure::Code::HubNoSuchObserver);
        QCOMPARE(hub.observers.remove(hub.laptop).error().code(), Failure::Code::HubNoSuchObserver);
        QCOMPARE(hub.observers.remove({}).error().code(), Failure::Code::HubNoSuchObserver);
        QCOMPARE(hub.lines().size(), 3);
        const auto removed = hub.observers.remove(added->fingerprint);
        QVERIFY2(removed, qPrintable(whyNot(removed)));
        QCOMPARE(hub.lines().size(), 2);
        QVERIFY(!read(hub.keys).contains("observe"));
        QVERIFY(!hub.observers.byFingerprint(added->fingerprint));
    }

    void aHubTakesOnlySoManyObservers() {
        Hub hub;
        for (int at = 0; at < HubObservers::most; ++at)
            QVERIFY(hub.observe(hub.key(QString::number(at))));
        const auto refused = hub.observe(hub.key(u"one-more"_s));
        QVERIFY(!refused);
        QCOMPARE(refused.error().code(), Failure::Code::HubTooManyObservers);
        QCOMPARE(hub.lines().size(), HubObservers::most);
    }

    void theOwnersSessionAddsListsAndRemovesThem() {
        Hub hub;
        QVERIFY(hub.linkLaptop());
        QByteArray libraries = R"({"ok": true, "libraries": [{"name": "home"}]})";
        QByteArrayList relayed;
        HubSession session(hub.computers, hub.laptop, [&](const QByteArray &request) {
            relayed << request;
            return libraries;
        });
        const auto answer = [&session](const QJsonObject &request) {
            return object(session.answer(QJsonDocument(request).toJson(QJsonDocument::Compact)));
        };
        const QJsonObject greeted = object(session.answer(hello.trimmed()));
        for (const char *request : {"observer-add", "observer-remove", "observers"})
            QVERIFY(greeted.value("requests").toArray().contains(QLatin1StringView(request)));
        // The report is the daemon's to give an observer's command, never a computer's session.
        QVERIFY(!greeted.value("requests").toArray().contains(u"report"_s));
        const QJsonObject report = answer({{"request", "report"}, {"observer", "SHA256:x"}});
        QVERIFY(!report.value("ok").toBool());
        QCOMPARE(report.value("error").toString(), u"The hub takes no request called report."_s);
        QVERIFY(relayed.isEmpty());

        // The hub's host key, for the observer to pin.
        const auto hostKey = SshKey::generate(hub.dir.filePath(u"host"_s), u"hub"_s);
        QVERIFY(hostKey);
        QVERIFY(QDir().mkpath(hub.dir.filePath(u"home/ssh"_s)));
        QVERIFY(QFile::copy(hub.dir.filePath(u"host.pub"_s), hub.dir.filePath(u"home/ssh/ssh_host_ed25519_key.pub"_s)));
        const QString key = hub.key(u"ha"_s);
        const QJsonObject added = answer({{"request", "observer-add"}, {"key", key}});
        QVERIFY2(added.value("ok").toBool(), qPrintable(QString::fromUtf8(QJsonDocument(added).toJson())));
        QCOMPARE(added.value("observer").toObject().value("library").toString(), u"home"_s);
        QCOMPARE(added.value("observer").toObject().value("titles").toBool(true), false);
        QCOMPARE(added.value("host_keys").toArray().size(), 1);
        QCOMPARE(added.value("host_keys").toArray().first().toObject().value("fingerprint").toString(), SshKey::fingerprint(*hostKey));
        const QString fingerprint = added.value("observer").toObject().value("fingerprint").toString();
        const QJsonObject listed = answer({{"request", "observers"}});
        QCOMPARE(listed.value("observers").toArray().size(), 1);
        QVERIFY(!listed.value("observers").toArray().first().toObject().contains("key"));
        // Which computer added it is kept and told.
        QCOMPARE(listed.value("observers").toArray().first().toObject().value("added_by").toString(), u"laptop"_s);
        QCOMPARE(hub.observers.addedBy(u"laptop"_s), QStringList{fingerprint});
        QCOMPARE(hub.observers.addedBy(u"desktop"_s), QStringList());

        // Only what is asked as it should be: titles a plain yes or no, a library the hub keeps.
        for (const QJsonObject &bad :
             {QJsonObject{{"request", "observer-add"}, {"key", key}, {"titles", "yes"}},
              QJsonObject{{"request", "observer-add"}, {"key", key}, {"titles", 1}},
              QJsonObject{{"request", "observer-add"}, {"key", key}, {"library", 2}}, QJsonObject{{"request", "observer-add"}, {"key", 5}},
              QJsonObject{{"request", "observer-add"}, {"key", key}, {"library", "../home"}},
              QJsonObject{{"request", "observer-add"}, {"key", key + u" comment"_s}}})
            QVERIFY(!answer(bad).value("ok").toBool());
        QVERIFY(!hub.observers.byFingerprint(fingerprint)->titles);
        libraries = R"({"ok": true, "libraries": [{"name": "home"}, {"name": "work"}]})";
        const QString second = hub.key(u"second"_s);
        QVERIFY(!answer({{"request", "observer-add"}, {"key", second}}).value("ok").toBool()); // which one?
        QVERIFY(answer({{"request", "observer-add"}, {"key", second}, {"library", "work"}, {"titles", true}}).value("ok").toBool());
        // The daemon down, nothing is written.
        libraries = R"({"ok": false, "error": "No hub is running here."})";
        const QJsonObject down = answer({{"request", "observer-add"}, {"key", hub.key(u"third"_s)}});
        QCOMPARE(down.value("error").toString(), u"No hub is running here."_s);
        QCOMPARE(hub.observers.observers().size(), 2);

        QVERIFY(answer({{"request", "observer-remove"}, {"fingerprint", fingerprint}}).value("ok").toBool());
        QVERIFY(!answer({{"request", "observer-remove"}, {"fingerprint", fingerprint}}).value("ok").toBool());
        QCOMPARE(hub.observers.observers().size(), 1);
        QVERIFY(!session.over());
    }

    void aComputerNotTheOwnersManagesNone() {
        Hub hub;
        QVERIFY(hub.linkLaptop());
        // The hub's record says its owner is someone else: the hello is refused, and nothing is asked.
        QByteArray record = read(hub.state + u"/computers.json"_s);
        QJsonObject kept = object(record);
        kept.insert(u"owner"_s, u"p:someone-else"_s);
        QVERIFY(Fixtures::write(hub.state + u"/computers.json"_s, QJsonDocument(kept).toJson()));
        HubSession session(hub.computers, hub.laptop, [](const QByteArray &) { return QByteArray(); });
        QVERIFY(!object(session.answer(hello.trimmed())).value("ok").toBool());
        QVERIFY(session.over());
        QVERIFY(!object(session.answer(R"({"request": "observers"})")).value("ok").toBool());
    }

    // The session is open already, so its hello said nothing of this: each request is checked again.
    void aSessionWhoseComputerStopsBeingTheOwnersManagesNone() {
        Hub hub;
        QVERIFY(hub.linkLaptop());
        const auto added = hub.observe(hub.key(u"ha"_s));
        QVERIFY(added);
        HubSession session(hub.computers, hub.laptop,
                           [](const QByteArray &) { return QByteArray(R"({"ok": true, "libraries": [{"name": "home"}]})"); });
        QVERIFY(object(session.answer(hello.trimmed())).value("ok").toBool());
        QJsonObject kept = object(read(hub.state + u"/computers.json"_s));
        kept.insert(u"owner"_s, u"p:someone-else"_s);
        kept.remove(u"owner_ids"_s);
        QVERIFY(Fixtures::write(hub.state + u"/computers.json"_s, QJsonDocument(kept).toJson()));
        const QByteArray keys = read(hub.keys);
        const QByteArray observers = read(hub.state + u"/observers.json"_s);
        const QJsonValue notOwner = HubRequests::refusal(Failure(Failure::Code::HubNotOwner)).value("error");
        for (const QJsonObject &request :
             {QJsonObject{{"request", "observer-add"}, {"key", hub.key(u"second"_s)}}, QJsonObject{{"request", "observers"}},
              QJsonObject{{"request", "observer-remove"}, {"fingerprint", added->fingerprint}}}) {
            const QJsonObject refused = object(session.answer(QJsonDocument(request).toJson(QJsonDocument::Compact)));
            QVERIFY2(!refused.value("ok").toBool() && !refused.contains("observers"), qPrintable(request.value("request").toString()));
            QCOMPARE(refused.value("error"), notOwner);
        }
        QCOMPARE(read(hub.keys), keys);
        QCOMPARE(read(hub.state + u"/observers.json"_s), observers);
    }

    // A computer forgotten takes none of the observers it added with it, and says which they are.
    void aForgottenComputersObserversAreNamed() {
        Hub hub;
        QVERIFY(hub.linkLaptop());
        const auto desktop = hub.link(u"desktop"_s, hub.key(u"desktop"_s));
        QVERIFY(desktop);
        const auto added = hub.observers.add({.key = hub.key(u"ha"_s), .library = u"home"_s, .titles = false, .by = u"desktop"_s});
        QVERIFY(added);
        QCOMPARE(hub.observers.byFingerprint(added->fingerprint)->addedBy, u"desktop"_s);
        HubSession session(hub.computers, hub.laptop, [](const QByteArray &) { return QByteArray(); });
        QVERIFY(object(session.answer(hello.trimmed())).value("ok").toBool());
        const QJsonObject forgotten = object(session.answer(R"({"request": "forget", "name": "desktop"})"));
        QVERIFY(forgotten.value("ok").toBool());
        QCOMPARE(forgotten.value("observers").toArray(), QJsonArray{added->fingerprint});
        QVERIFY(hub.observers.byFingerprint(added->fingerprint));
    }

    void onlyTheReportIsAskedFor_data() {
        QTest::addColumn<QString>("command");
        QTest::addColumn<bool>("report");
        QTest::newRow("nothing") << QString() << true;
        QTest::newRow("the report") << u"omabook hub observe"_s << true;
        QTest::newRow("by its path") << u"/usr/bin/omabook hub observe"_s << true;
        QTest::newRow("a cover") << QString(64, u'a') << false;
        QTest::newRow("the report with a cover") << u"omabook hub observe "_s + QString(64, u'a') << false;
        QTest::newRow("another's key") << u"omabook hub observe --key 'SHA256:x'"_s << false;
        QTest::newRow("the session") << u"omabook hub session"_s << false;
        QTest::newRow("then a shell") << u"omabook hub observe; sh"_s << false;
        QTest::newRow("a second line") << u"omabook hub observe\nsh"_s << false;
        QTest::newRow("a line before") << u"sh\nomabook hub observe"_s << false;
        QTest::newRow("a shell") << u"sh"_s << false;
    }
    void onlyTheReportIsAskedFor() {
        QFETCH(QString, command);
        QFETCH(bool, report);
        QCOMPARE(HubObserve::asksForReport(command), report);
    }

    void theInputIsACoversIdOrNothing_data() {
        QTest::addColumn<QByteArray>("input");
        QTest::addColumn<bool>("taken");
        const QByteArray id = QByteArray("0123456789abcdef").repeated(4);
        QTest::newRow("nothing") << QByteArray() << true;
        QTest::newRow("an empty line") << QByteArray("\n") << true;
        QTest::newRow("an id") << id << true;
        QTest::newRow("an id's line") << id + '\n' << true;
        QTest::newRow("too short") << id.chopped(1) + '\n' << false;
        QTest::newRow("too long") << id + "0\n" << false;
        QTest::newRow("capitals") << id.toUpper() + '\n' << false;
        QTest::newRow("not hex") << id.chopped(1) + "g\n" << false;
        QTest::newRow("a space") << ' ' + id + '\n' << false;
        QTest::newRow("a carriage return") << id + "\r\n" << false;
        QTest::newRow("a second line") << id + "\nx" << false;
        QTest::newRow("two empty lines") << QByteArray("\n\n") << false;
        QTest::newRow("a nul") << id.chopped(1) + '\0' << false;
        QTest::newRow("a request") << QByteArray(R"({"request":"status"})") << false;
        QTest::newRow("a great deal") << QByteArray(60000, 'a') << false;
    }
    void theInputIsACoversIdOrNothing() {
        QFETCH(QByteArray, input);
        QFETCH(bool, taken);
        std::array<int, 2> ends{};
        QCOMPARE(::pipe(ends.data()), 0);
        const auto closed = qScopeGuard([&ends] { ::close(ends[0]); });
        // No more than a pipe holds, so writing never waits.
        QCOMPARE(::write(ends[1], input.constData(), static_cast<std::size_t>(input.size())), input.size());
        ::close(ends[1]);
        const auto said = HubObserve::readInput(ends[0], std::chrono::seconds(5));
        QVERIFY(said);
        QVERIFY(said->size() <= 66);
        const auto cover = HubObserve::coverIn(*said);
        QCOMPARE(cover.has_value(), taken);
        if (taken)
            QCOMPARE(cover->toLatin1(), input.trimmed());
    }

    // An observer that keeps its input open isn't waited for past the deadline;
    // one that ends its line is answered at once.
    void anInputThatNeverEndsIsGivenUp() {
        std::array<int, 2> ends{};
        QCOMPARE(::pipe(ends.data()), 0);
        const auto closed = qScopeGuard([&ends] {
            ::close(ends[0]);
            ::close(ends[1]);
        });
        QVERIFY(!HubObserve::readInput(ends[0], std::chrono::milliseconds(200)));
        QCOMPARE(::write(ends[1], "ab", 2), 2);
        QVERIFY(!HubObserve::readInput(ends[0], std::chrono::milliseconds(200)));
        QCOMPARE(::write(ends[1], "\n", 1), 1);
        QCOMPARE(HubObserve::readInput(ends[0], std::chrono::seconds(5)), QByteArray("\n"));
    }

    void onlySoManyOfOneObserverAreAnsweredAtOnce() {
        const QTemporaryDir state;
        std::vector<HubObserve::Place> taken;
        for (int at = 0; at < HubObserve::atOnce; ++at) {
            auto place = HubObserve::Place::take(state.path(), u"SHA256:one/with+slashes"_s);
            QVERIFY(place);
            taken.push_back(std::move(*place));
        }
        QVERIFY(!HubObserve::Place::take(state.path(), u"SHA256:one/with+slashes"_s));
        // Another observer is not held up by it.
        QVERIFY(HubObserve::Place::take(state.path(), u"SHA256:another"_s));
        taken.pop_back();
        QVERIFY(HubObserve::Place::take(state.path(), u"SHA256:one/with+slashes"_s));
    }

    void oneObserversRefusalsAreWrittenOnceAnHour() {
        const QTemporaryDir state;
        const QDateTime then = QDateTime::currentDateTimeUtc();
        const auto logged = [&](const QString &observer, qint64 after) {
            return HubObserve::toLog(state.path(), observer, then.addSecs(after));
        };
        QCOMPARE(logged(u"SHA256:one"_s, 0), std::optional(0));
        QCOMPARE(logged(u"SHA256:one"_s, 1), std::nullopt);
        QCOMPARE(logged(u"SHA256:one"_s, 3599), std::nullopt);
        QCOMPARE(logged(u"SHA256:another"_s, 2), std::optional(0));
        QCOMPARE(logged(u"SHA256:one"_s, 3600), std::optional(2));
        QCOMPARE(logged(u"SHA256:one"_s, 3601), std::nullopt);
        // A clock set back doesn't hold the lines off.
        QCOMPARE(logged(u"SHA256:one"_s, -60), std::optional(1));
    }

    void aDaemonThatIsDownOrBusyIsAReportAndItsWordsStayThere() {
        const QTemporaryDir nothing;
        const auto down = HubObserve::ask(nothing.filePath(u"none"_s), u"SHA256:x"_s, {});
        QCOMPARE(down.code, 0);
        QCOMPARE(down.line.value("report").toInt(), 1);
        QCOMPARE(down.line.value("hub").toObject().value("daemon").toString(), u"down"_s);
        QCOMPARE(down.line.keys(), (QStringList{u"generated"_s, u"hub"_s, u"report"_s}));

        FakeDaemon daemon;
        QVERIFY(daemon.listen());
        // Asked on a thread of its own, so the fake daemon here answers meanwhile.
        const auto asked = [&daemon](std::chrono::milliseconds wait) {
            std::optional<HubObserve::Answer> answer;
            const std::unique_ptr<QThread> asking(
                QThread::create([&] { answer = HubObserve::ask(daemon.socket, u"SHA256:x"_s, u"abc"_s, wait); }));
            asking->start();
            if (!QTest::qWaitFor([&asking] { return asking->isFinished(); }, 20000))
                asking->wait();
            return answer.value_or(HubObserve::Answer{});
        };
        const auto busy = asked(std::chrono::milliseconds(500));
        QCOMPARE(busy.code, 0);
        QCOMPARE(busy.line.value("hub").toObject().value("daemon").toString(), u"not-answering"_s);
        // What it asks is the report for its own key, and the cover.
        QCOMPARE(object(daemon.asked.value(0)), (QJsonObject{{"request", "report"}, {"observer", "SHA256:x"}, {"cover", "abc"}}));
        daemon.answer = R"({"ok": false, "error": "The library /home/me/Secret Books is broken."})";
        const auto failed = asked(std::chrono::seconds(10));
        QCOMPARE(failed.code, 1);
        QCOMPARE(errorOf(failed.line), u"unavailable"_s);
        QVERIFY(!QJsonDocument(failed.line).toJson().contains("Secret"));
        daemon.answer = R"({"ok": true, "refused": "too-often", "retry_after": 42})";
        const auto often = asked(std::chrono::seconds(10));
        QCOMPARE(errorOf(often.line), u"too-often"_s);
        QCOMPARE(often.line.value("error").toObject().value("retry_after").toInt(), 42);
        daemon.answer = R"({"ok": true, "refused": "/home/me", "report": {}})";
        QCOMPARE(errorOf(asked(std::chrono::seconds(10)).line), u"unavailable"_s);
    }

    void theCommandAnswersOneReportAndRefusesTheRest() {
        HubHome hub;
        QVERIFY(hub.add());
        // The daemon down: a report saying so, and no library opened or made for it.
        const auto [down, report] = hub.observe({});
        QCOMPARE(down, 0);
        QCOMPARE(report.value("hub").toObject().value("daemon").toString(), u"down"_s);
        QVERIFY(!report.contains("reading") && !report.contains("work"));
        QVERIFY(librariesUnder(hub.dir.path()).isEmpty());
        QCOMPARE(hub.observe({}, {{u"SSH_ORIGINAL_COMMAND"_s, u"omabook hub observe"_s}}).first, 0);
        // What ssh was asked is never what the observer says: a cover there is refused as any command.
        const QString pwned = hub.dir.filePath(u"pwned"_s);
        for (const QString &command :
             {QString(64, u'a'), u"touch '%1'"_s.arg(pwned), u"omabook hub session"_s, u"omabook hub observer list"_s}) {
            const auto [code, refused] = hub.observe({}, {{u"SSH_ORIGINAL_COMMAND"_s, command}});
            QCOMPARE(code, 1);
            QCOMPARE(errorOf(refused), u"only-report"_s);
            QVERIFY(!QJsonDocument(refused).toJson().contains(command.toUtf8()));
        }
        QVERIFY(!QFileInfo::exists(pwned));
        QCOMPARE(errorOf(hub.observe({}, {{u"SSH_TTY"_s, u"/dev/pts/9"_s}}).second), u"only-report"_s);
        QCOMPARE(errorOf(hub.observe({}, {{u"SSH_AUTH_SOCK"_s, u"/tmp/agent"_s}}).second), u"only-report"_s);
        QCOMPARE(errorOf(hub.observe("touch x\n").second), u"bad-input"_s);
        QCOMPARE(errorOf(hub.observe({}, {}, u"SHA256:nobody"_s).second), u"not-an-observer"_s);
        // Removed, it is answered no more.
        QVERIFY(hub.observers.remove(hub.fingerprint));
        const auto [gone, refused] = hub.observe({});
        QCOMPARE(gone, 1);
        QCOMPARE(errorOf(refused), u"not-an-observer"_s);
    }

    // However often it is refused, the log's history stays.
    void manyRefusalsAreOneLineOfTheLog() {
        HubHome hub;
        QVERIFY(hub.add());
        for (int at = 0; at < 6; ++at)
            QCOMPARE(errorOf(hub.observe(at % 2 == 0 ? "touch x\n" : "y\n").second), u"bad-input"_s);
        const auto lines = Log::read({.lines = 1000}, hub.home + u"/state/omabook-hub"_s);
        QCOMPARE(std::ranges::count_if(lines, [](const Log::Entry &entry) { return entry.message.contains(u"refused"_s); }), 1);
    }

    // The program's own settings are none of an observer's: nothing of them is read out to it, and nothing written,
    // by a start that would otherwise bring a config.json up to date or keep a log of its own.
    void theCommandNeitherSaysNorWritesAnythingElse_data() {
        QTest::addColumn<QByteArray>("config");
        QTest::newRow("a broken config.json") << QByteArray("{ broken");
        QTest::newRow("an older config.json") << QByteArray(R"({"ai_provider": "claude"})");
        QTest::newRow("none yet") << QByteArray();
    }
    void theCommandNeitherSaysNorWritesAnythingElse() {
        QFETCH(QByteArray, config);
        HubHome hub;
        QVERIFY(hub.add());
        const QString file = hub.home + u"/config/omabook/config.json"_s;
        if (!config.isEmpty())
            QVERIFY(QDir().mkpath(QFileInfo(file).absolutePath()) && Fixtures::write(file, config));
        // HubHome::observe fails whatever says something on standard error.
        const auto [reported, report] = hub.observe({});
        QCOMPARE(reported, 0);
        QCOMPARE(report.value("report").toInt(), 1);
        const auto [code, refused] = hub.observe("nonsense\n");
        QCOMPARE(code, 1);
        QCOMPARE(errorOf(refused), u"bad-input"_s);
        QCOMPARE(QFileInfo::exists(file), !config.isEmpty());
        QCOMPARE(read(file), config);
        QVERIFY(!QFileInfo::exists(hub.home + u"/state/omabook/omabook.log"_s));
    }

    // On the hub itself, by its user: what a computer's session lists and removes, and who added each.
    void theHubListsAndRemovesItsOwnObservers() {
        const Computers computers;
        QCOMPARE(computers.omabook(u"here"_s, {u"hub"_s, u"add"_s, u"hub"_s, u"--name"_s, u"laptop"_s}).first, 0);
        QProcess daemon;
        const QString started = startDaemon(daemon, computers.hubHome(), u"Omega"_s);
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const auto stopping = qScopeGuard([&daemon] { stop(daemon); });
        const auto key = SshKey::generate(computers.dir.filePath(u"observer"_s), u"observer"_s);
        QVERIFY(key);
        const QString fingerprint = SshKey::fingerprint(*key);
        const auto [added, said] = computers.omabook(u"here"_s, {u"hub"_s, u"observer"_s, u"add"_s, SshKey::line(*key)});
        QVERIFY2(added == 0, qPrintable(said));
        // No key's forced command reaches the hub's own commands.
        const QString removing = u"omabook hub observer remove "_s + fingerprint;
        QVERIFY(computers.withKey(u"here"_s, removing, {}).first != 0);
        const auto [listed, there] = computers.omabook(u"there"_s, {u"hub"_s, u"observer"_s, u"list"_s});
        QVERIFY2(listed == 0 && there.contains(fingerprint) && there.contains(u" by laptop"_s), qPrintable(there));
        // Forgotten on the hub or from a computer, the computer's observers are named.
        const auto [forgot, gone] = computers.omabook(u"there"_s, {u"hub"_s, u"forget"_s, u"laptop"_s});
        QVERIFY2(forgot == 0 && gone.contains(u"omabook hub observer remove <fingerprint>"_s) && gone.contains(fingerprint),
                 qPrintable(gone));
        QCOMPARE(computers.omabook(u"here"_s, {u"hub"_s, u"add"_s, u"hub"_s, u"--name"_s, u"laptop"_s}).first, 0);
        const auto [forgotten, remote] = computers.omabook(u"here"_s, {u"hub"_s, u"forget"_s, u"hub"_s, u"laptop"_s});
        QVERIFY2(forgotten == 0 && remote.contains(u"omabook hub observer remove hub <fingerprint>"_s) && remote.contains(fingerprint),
                 qPrintable(remote));
        // The observer outlived its computer: the hub takes it away.
        const auto [removed, done] = computers.omabook(u"there"_s, {u"hub"_s, u"observer"_s, u"remove"_s, fingerprint});
        QVERIFY2(removed == 0 && done.contains(u"is removed from this hub"_s), qPrintable(done));
        QVERIFY(computers.keyLines().isEmpty());
        const auto lines = Log::read({.lines = 1000}, computers.hubHome() + u"/state/omabook-hub"_s);
        for (const QString &line : {u"laptop added an observer: "_s + fingerprint,
                                    u"The observer "_s + fingerprint + u" that laptop added was removed by the hub itself"_s})
            QVERIFY2(std::ranges::any_of(lines, [&line](const Log::Entry &entry) { return entry.message.contains(line); }),
                     qPrintable(line));
        QCOMPARE(computers.omabook(u"there"_s, {u"hub"_s, u"observer"_s, u"remove"_s, fingerprint}).first, 1);
    }

    void theRunningDaemonAnswersItsObservers() {
        HubHome hub;
        QVERIFY(hub.add());
        QProcess daemon;
        const QString started = startDaemon(daemon, hub.home, u"Omega"_s);
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const auto stopping = qScopeGuard([&daemon] { stop(daemon); });
        const auto [code, report] = hub.observe(QByteArray(64, 'a') + '\n');
        QCOMPARE(code, 0);
        QCOMPARE(report.value("hub").toObject().value("daemon").toString(), u"running"_s);
        QCOMPARE(report.value("reading").toObject().value("available").toBool(), true);
        const QByteArray said = QJsonDocument(report).toJson();
        QVERIFY(!said.contains("Omega") && !said.contains(hub.dir.path().toUtf8()));
        // Asked over and over, it is held off for a while.
        int often = 0;
        for (int at = 0; at < 12 && often == 0; ++at)
            if (errorOf(hub.observe({}).second) == u"too-often"_s)
                often = at + 2;
        QCOMPARE(often, 11);
    }

    // Through the person's own commands: added from a linked computer, with the
    // key as its file has it, whose comment stays on the computer.
    void theOwnerManagesObserversFromALinkedComputer() {
        const Computers computers;
        QCOMPARE(computers.omabook(u"here"_s, {u"hub"_s, u"add"_s, u"hub"_s, u"--name"_s, u"laptop"_s}).first, 0);
        QProcess daemon;
        const QString started = startDaemon(daemon, computers.hubHome(), u"Omega"_s);
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const auto stopping = qScopeGuard([&daemon] { stop(daemon); });
        const auto host = SshKey::generate(computers.dir.filePath(u"host"_s), u"hub"_s);
        QVERIFY(host && QDir().mkpath(computers.hubHome() + u"/ssh"_s));
        QVERIFY(QFile::copy(computers.dir.filePath(u"host.pub"_s), computers.hubHome() + u"/ssh/ssh_host_ed25519_key.pub"_s));
        QVERIFY(QDir().mkpath(computers.home(u"ha"_s) + u"/data/omabook/hubs"_s));
        const auto key = SshKey::generate(computers.keyOf(u"ha"_s), u"homeassistant"_s);
        QVERIFY(key);
        const QString line = SshKey::line(*key);
        const auto [added, said] = computers.omabook(
            u"here"_s, {u"hub"_s, u"observer"_s, u"add"_s, line + u" homeassistant@house"_s, u"--titles"_s, u"--library"_s, u"home"_s});
        QVERIFY2(added == 0, qPrintable(said));
        QVERIFY2(said.contains(SshKey::fingerprint(*host)) && said.contains(SshKey::fingerprint(*key)), qPrintable(said));
        QCOMPARE(computers.keyLines().size(), 2);
        QVERIFY(computers.keyLines().at(1).endsWith(line));
        // Its key there runs the report, whatever is asked of it.
        const auto [reported, report] = computers.withKey(u"ha"_s, u"omabook hub observe"_s, {});
        QVERIFY2(reported == 0 && report.contains(u"Omega"_s) == false, qPrintable(report));
        QCOMPARE(object(report.toUtf8()).value("report").toInt(), 1);
        const auto [asked, refused] = computers.withKey(u"ha"_s, u"omabook hub session"_s, hello);
        QVERIFY2(asked == 1 && refused.contains(u"only-report"_s), qPrintable(refused));
        // No computer of the hub's, and no key to link one with.
        const auto [listed, machines] = computers.omabook(u"here"_s, {u"hub"_s, u"computers"_s, u"hub"_s});
        QVERIFY2(listed == 0 && !machines.contains(SshKey::fingerprint(*key)), qPrintable(machines));
        const auto [all, observers] = computers.omabook(u"here"_s, {u"hub"_s, u"observer"_s, u"list"_s, u"hub"_s});
        QVERIFY2(all == 0 && observers.contains(SshKey::fingerprint(*key) + u"  reads home, with titles"_s), qPrintable(observers));
        const auto [removed, gone] = computers.omabook(u"here"_s, {u"hub"_s, u"observer"_s, u"remove"_s, SshKey::fingerprint(*key)});
        QVERIFY2(removed == 0, qPrintable(gone));
        QCOMPARE(computers.keyLines().size(), 1);
        QVERIFY(computers.withKey(u"ha"_s, u"omabook hub observe"_s, {}).first != 0);
        // A key with options before it goes nowhere.
        const auto [bad, why] = computers.omabook(u"here"_s, {u"hub"_s, u"observer"_s, u"add"_s, u"command=\"sh\" "_s + line});
        QVERIFY2(bad != 0, qPrintable(why));
        QCOMPARE(computers.keyLines().size(), 1);
    }

    // As linking: a hub that lets ssh in without keys could hold none to the report (#252).
    void aHubThatLetsInWithoutKeysTakesNoObserver() {
        const Computers computers;
        QCOMPARE(computers.omabook(u"here"_s, {u"hub"_s, u"add"_s, u"hub"_s, u"--name"_s, u"laptop"_s}).first, 0);
        const QStringList before = computers.keyLines();
        QVERIFY(Fixtures::write(computers.hubHome() + u"/tailscale-ssh"_s, "on"));
        const auto key = SshKey::generate(computers.dir.filePath(u"observer"_s), u"observer"_s);
        QVERIFY(key);
        const auto [added, said] = computers.omabook(u"here"_s, {u"hub"_s, u"observer"_s, u"add"_s, SshKey::line(*key)});
        QVERIFY2(added != 0 && said.contains(u"tailscale set --ssh=false"_s), qPrintable(said));
        QCOMPARE(computers.keyLines(), before);
    }

    void anOlderHubIsSaidToHaveNoObservers() {
        const QTemporaryDir dir;
        const QString links = dir.filePath(u"links"_s);
        QVERIFY(QDir().mkpath(links) && SshKey::generate(links + u"/key"_s, u"laptop"_s));
        QVERIFY(Fixtures::write(links + u"/hubs.json"_s, R"([{"host": "hub", "computer": "laptop"}])"));
        // A hub from before: its hello names no observer request. sshd turns away a client with no key.
        const QString ssh = dir.filePath(u"ssh"_s);
        QVERIFY(!Fixtures::script(ssh, "case \"$*\" in *PreferredAuthentications=none*) exit 255 ;; esac\n"
                                       "read -r _\n"
                                       "echo '{\"ok\": true, \"protocol\": 1, \"requests\": [\"hello\", \"status\"]}'\n"
                                       "cat >/dev/null\n")
                     .isEmpty());
        const HubLinks hubs(links, {ssh}, dir.filePath(u"person.key"_s));
        for (const char *request : {"observers", "observer-add", "observer-remove"}) {
            const auto answer = hubs.observers(u"hub"_s, {{"request", request}});
            QVERIFY(!answer);
            QCOMPARE(answer.error().code(), Failure::Code::HubNoObservers);
        }
    }

    // The container's login, the account's shell, lets through the forced
    // command as the hub writes it, matched whole, and nothing near it.
    void theImagesLoginRunsOnlyTheHubsCommands() {
        const QTemporaryDir dir;
        QByteArray login = read(QString::fromLatin1(OMABOOK_SOURCE_DIR) + u"/packaging/container/login"_s);
        QVERIFY(!login.isEmpty());
        const QString omabook = dir.filePath(u"omabook"_s);
        QVERIFY(!Fixtures::script(omabook, "printf '%s|' \"$@\"\n").isEmpty());
        login.replace("exec /usr/bin/omabook", "exec " + omabook.toUtf8());
        QVERIFY(login.contains("places=/run/omabook-hub\n"));
        login.replace("places=/run/omabook-hub\n", "places=" + dir.path().toUtf8() + '\n');
        QVERIFY(Fixtures::write(dir.filePath(u"login"_s), login));
        const auto run = [&dir](const QStringList &arguments) {
            QProcess process;
            process.start(u"bash"_s, QStringList{dir.filePath(u"login"_s)} + arguments);
            process.waitForFinished(20000);
            return std::pair{process.exitCode(), QString::fromUtf8(process.readAllStandardOutput())};
        };
        // The line the hub writes, as sshd hands it to the shell.
        HubObservers observers(dir.filePath(u"state"_s), dir.filePath(u"home/.ssh/authorized_keys"_s), {u"/usr/bin/omabook"_s});
        const auto key = SshKey::generate(dir.filePath(u"key"_s), u"ha"_s);
        QVERIFY(key && observers.add({.key = SshKey::line(*key), .library = u"home"_s}));
        const QString command = QString::fromUtf8(read(dir.filePath(u"home/.ssh/authorized_keys"_s))).section(u'"', 1, 1);
        QCOMPARE(run({u"-c"_s, command}), (std::pair{0, u"hub|observe|--key|%1|"_s.arg(SshKey::fingerprint(*key))}));
        for (const QString &other :
             {command + u" "_s, command + u"; sh"_s, command + u"\nsh"_s, u"sh\n"_s + command, u" "_s + command,
              command + u" --key 'SHA256:other'"_s, u"'/tmp/omabook' hub observe --key 'SHA256:abc'"_s, u"'/usr/bin/omabook' hub observe"_s,
              u"'/usr/bin/omabook' hub observe --key 'SHA256:a'b'"_s, u"'/usr/bin/omabook' hub observe --key 'SHA256:$(id)'"_s,
              u"'/usr/bin/omabook' hub run --key 'SHA256:abc'"_s, u"'/usr/bin/omabook' hub observer list"_s,
              u"'/usr/bin/omabook' hub observer remove 'SHA256:abc'"_s, u"omabook hub observe"_s, u"sh"_s}) {
            const auto [code, printed] = run({u"-c"_s, other});
            QVERIFY2(code == 1 && printed.isEmpty(), qPrintable(other));
        }
        QCOMPARE(run({u"-c"_s, command, u"sh"_s}).first, 1);
        QCOMPARE(run({command}).first, 1);
        QCOMPARE(run({}).first, 1);
    }

    // The two places of an observer are taken by the container's login, before there is an omabook to take memory.
    void theImagesLoginStartsOnlyTwoOfOneObservers() {
        const QTemporaryDir dir;
        QByteArray login = read(QString::fromLatin1(OMABOOK_SOURCE_DIR) + u"/packaging/container/login"_s);
        const QString omabook = dir.filePath(u"omabook"_s);
        // A stand-in that goes on until its input ends.
        QVERIFY(!Fixtures::script(omabook, "echo started\ncat >/dev/null\n").isEmpty());
        login.replace("exec /usr/bin/omabook", "exec " + omabook.toUtf8());
        login.replace("places=/run/omabook-hub\n", "places=" + dir.path().toUtf8() + '\n');
        QVERIFY(Fixtures::write(dir.filePath(u"login"_s), login));
        std::vector<std::unique_ptr<QProcess>> running;
        // What a login for the key says first: "started", or its refusal.
        const auto ask = [&](const QString &fingerprint) {
            auto &process = *running.emplace_back(std::make_unique<QProcess>());
            process.start(u"bash"_s, {dir.filePath(u"login"_s), u"-c"_s, u"'/usr/bin/omabook' hub observe --key '%1'"_s.arg(fingerprint)});
            std::ignore = QTest::qWaitFor([&process] { return process.canReadLine(); }, 20000);
            return process.readLine().trimmed();
        };
        // Waited for, whether it has ended already or not.
        const auto ended = [](QProcess &process) {
            return QTest::qWaitFor([&process] { return process.state() == QProcess::NotRunning; }, 20000);
        };
        const auto end = [&ended](QProcess &process) {
            process.closeWriteChannel();
            return ended(process);
        };
        const QString key = u"SHA256:with/slashes+in/it"_s;
        QCOMPARE(ask(key), QByteArray("started"));
        QCOMPARE(ask(key), QByteArray("started"));
        QCOMPARE(object(ask(key)), HubObserve::refusal(u"busy"_s));
        QVERIFY(ended(*running.back()));
        QCOMPARE(running.back()->exitCode(), 1);
        // Another observer is not held up by it.
        QCOMPARE(ask(u"SHA256:another"_s), QByteArray("started"));
        // A place is free again once its command ends.
        QVERIFY(end(*running.front()));
        QCOMPARE(ask(key), QByteArray("started"));
        for (const auto &process : running)
            QVERIFY(end(*process));
        // With nowhere to lock a place, none is started.
        login.replace("places=" + dir.path().toUtf8(), "places=" + dir.path().toUtf8() + "/none");
        QVERIFY(Fixtures::write(dir.filePath(u"login"_s), login));
        QCOMPARE(object(ask(key)), HubObserve::refusal(u"unavailable"_s));
        QVERIFY(end(*running.back()));
    }

    // The gate of the person's own keys runs the linking and nothing else, the hub's own commands among the rest.
    void theImagesGateReachesNoneOfTheHubsOwnCommands() {
        for (const QString &command :
             {u"omabook 'hub' 'observer' 'list'"_s, u"omabook 'hub' 'observer' 'remove' 'SHA256:abc'"_s, u"omabook hub observer list"_s}) {
            QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
            environment.insert(u"SSH_ORIGINAL_COMMAND"_s, command);
            QProcess process;
            process.setProcessEnvironment(environment);
            process.start(u"bash"_s, {QString::fromLatin1(OMABOOK_SOURCE_DIR) + u"/packaging/container/admit"_s});
            QVERIFY(process.waitForFinished(20000));
            QCOMPARE(process.exitCode(), 1);
            QVERIFY2(process.readAllStandardError().contains("does nothing else"), qPrintable(command));
        }
    }

    void aRealSshdRunsNothingButTheReport() {
        RealHub hub;
        if (!hub.found())
            QSKIP("No sshd, ssh and ssh-agent on this computer to start a hub's sshd of the test's own.");
        const QString started = hub.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        QProcess daemon;
        const QString running = startDaemon(daemon, hub.home, u"Omega"_s);
        QVERIFY2(running.isEmpty(), qPrintable(running));
        const auto stopping = qScopeGuard([&daemon] { stop(daemon); });
        const auto key = SshKey::generate(hub.dir.filePath(u"ha"_s), u"ha"_s);
        QVERIFY(key);
        HubObservers observers = hub.computers.observers();
        const auto added = observers.add({.key = SshKey::line(*key), .library = u"home"_s});
        QVERIFY2(added, qPrintable(whyNot(added)));
        const auto [reported, report] = hub.client(u"ha"_s, {}, {}, {});
        QVERIFY2(reported == 0, qPrintable(report + hub.sshdLog().right(1500)));
        QCOMPARE(object(report.toUtf8()).value("hub").toObject().value("daemon").toString(), u"running"_s);
        // Whatever else is asked: another command, the session, a terminal's shell.
        const QString pwned = hub.dir.filePath(u"pwned"_s);
        for (const QString &command : {u"touch '%1'"_s.arg(pwned), u"omabook hub session"_s, u"id"_s}) {
            const auto [code, refused] = hub.client(u"ha"_s, {}, command, hello);
            QVERIFY2(code == 1 && refused.contains(u"only-report"_s) && !refused.contains(u"uid="_s), qPrintable(refused));
        }
        QVERIFY(!QFileInfo::exists(pwned));
        QVERIFY(hub.client(u"ha"_s, {u"-tt"_s}, {}, {}).second.contains(u"PTY allocation request failed"_s));
        const auto [forward, banner] = hub.client(u"ha"_s, {u"-W"_s, u"127.0.0.1:%1"_s.arg(hub.port)}, {}, {});
        QVERIFY2(forward != 0 && !banner.contains(u"SSH-2.0"_s), qPrintable(banner));

        // A connection open before the observer was removed asks no more.
        const QString control = hub.dir.filePath(u"cm"_s);
        QProcess master;
        master.setProcessEnvironment(hub.environment());
        master.start(hub.ssh, hub.arguments(u"ha"_s, {u"-M"_s, u"-N"_s, u"-S"_s, control}, {}));
        const auto ended = qScopeGuard([&master] {
            master.kill();
            master.waitForFinished(5000);
        });
        QVERIFY(QTest::qWaitFor([&control] { return QFileInfo::exists(control); }, 20000));
        QCOMPARE(hub.client(u"ha"_s, {u"-S"_s, control}, {}, {}).first, 0);
        QVERIFY(observers.remove(added->fingerprint));
        const auto [after, refused] = hub.client(u"ha"_s, {u"-S"_s, control}, {}, {});
        QVERIFY2(after == 1 && refused.contains(u"not-an-observer"_s), qPrintable(refused));
        QCOMPARE(master.state(), QProcess::Running); // the connection itself goes on
        // And a new one isn't let in.
        const auto [again, turnedAway] = hub.client(u"ha"_s, {}, {}, {});
        QVERIFY2(again != 0 && turnedAway.contains(u"Permission denied"_s), qPrintable(turnedAway));
    }
};

QTEST_GUILESS_MAIN(HubObserverTests)
#include "hubobserver_tests.moc"
