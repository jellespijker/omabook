// What the hub's image lets its keys run (#195, #335): the account's shell
// (packaging/container/login), which runs the hub's own forced commands alone,
// holds an observer's places for as long as its connections last and closes
// those that stay; and the gate of the person's own keys (admit). The scripts
// are run here as copies, pointed at temporary folders and a stand-in omabook;
// the whole image is tested by packaging/container/test-hub.sh.

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

#include "fixtures.h"
#include "hubkeyfile.h"
#include "hubobserve.h"
#include "hubobservers.h"
#include "sshkey.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QJsonObject object(const QByteArray &line) { return QJsonDocument::fromJson(line).object(); }

[[nodiscard]] QByteArray read(const QString &file) {
    QFile opened(file);
    return opened.open(QIODevice::ReadOnly) ? opened.readAll() : QByteArray();
}

} // namespace

class HubLoginTests : public QObject {
    Q_OBJECT

private slots:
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
        // The scripts spell what an observer's line holds as the hub writes it.
        const QByteArray marker = HubKeyFile::marker(u"observe"_s).toUtf8();
        QVERIFY(login.contains(marker));
        QVERIFY(read(QString::fromLatin1(OMABOOK_SOURCE_DIR) + u"/packaging/container/entrypoint"_s).contains(marker));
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

    // A connection whose client reads nothing, or never closes it, goes on after its command: the login holds the
    // observer's place for as long as the connection lasts, and closes one that lasts too long, or that it turned away.
    void theImagesLoginHoldsAPlaceForAsLongAsItsConnection() {
        const QTemporaryDir dir;
        QByteArray login = read(QString::fromLatin1(OMABOOK_SOURCE_DIR) + u"/packaging/container/login"_s);
        const QString omabook = dir.filePath(u"omabook"_s);
        QVERIFY(!Fixtures::script(omabook, "echo reported\n").isEmpty());
        login.replace("exec /usr/bin/omabook", "exec " + omabook.toUtf8());
        login.replace("places=/run/omabook-hub\n", "places=" + dir.path().toUtf8() + '\n');
        const QString here = dir.filePath(u"login"_s);
        QVERIFY(Fixtures::write(here, login));
        // A connection, as the login knows sshd's: a shell of that name, which runs the login `asks` times and stays.
        const QString sshd = dir.filePath(u"sshd-session"_s);
        QVERIFY(QFile::link(QStandardPaths::findExecutable(u"bash"_s), sshd));
        const QString command = u"'/usr/bin/omabook' hub observe --key 'SHA256:abc'"_s;
        const auto connection = [&](QProcess &process, int asks) {
            const QString ask = u"bash \"$1\" -c \"$2\"; "_s;
            process.start(sshd, {u"-c"_s, ask.repeated(asks) + u"echo done; read -r _; true"_s, u"sshd"_s, here, command});
            QByteArray said;
            std::ignore = QTest::qWaitFor(
                [&] {
                    said += process.readAllStandardOutput();
                    return said.contains("done\n");
                },
                20000);
            return said;
        };
        const auto asked = [&] {
            QProcess process;
            process.start(u"bash"_s, {here, u"-c"_s, command});
            process.waitForFinished(20000);
            return process.readAllStandardOutput().trimmed();
        };
        QProcess held;
        QCOMPARE(connection(held, 2), QByteArray("reported\nreported\ndone\n"));
        // Both commands have ended, and their connection hasn't.
        QCOMPARE(object(asked()), HubObserve::refusal(u"busy"_s));
        // One turned away is closed, and soon.
        QProcess turnedAway;
        QVERIFY(connection(turnedAway, 1).contains("busy"));
        QVERIFY(QTest::qWaitFor([&turnedAway] { return turnedAway.state() == QProcess::NotRunning; }, 20000));
        QCOMPARE(held.state(), QProcess::Running);
        // Ended, its places are free.
        held.closeWriteChannel();
        QVERIFY(held.waitForFinished(20000));
        QVERIFY(QTest::qWaitFor([&asked] { return asked() == "reported"; }, 20000));
        // And one that stays is closed once it has lasted too long.
        QVERIFY(login.contains("longest=90\n"));
        login.replace("longest=90\n", "longest=2\n");
        QVERIFY(Fixtures::write(here, login));
        QProcess stays;
        QCOMPARE(connection(stays, 1), QByteArray("reported\ndone\n"));
        QVERIFY(QTest::qWaitFor([&stays] { return stays.state() == QProcess::NotRunning; }, 20000));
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
};

QTEST_GUILESS_MAIN(HubLoginTests)
#include "hublogin_tests.moc"
