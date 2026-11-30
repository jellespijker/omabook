#pragma once

// A computer and its hub for the tests of what a key opens there
// (hublink_tests, hubobserver_tests): homes in temporary folders, a stand-in
// for ssh that plays the hub's sshd, the hub's daemon, and a real sshd of the
// test's own.

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QtTest>
#include <algorithm>
#include <utility>

#include "crypto.h"
#include "fixtures.h"
#include "howitis.h"
#include "hubcomputers.h"
#include "library.h"
#include "log.h"
#include "person.h"
#include "sshkey.h"

namespace HubReal {

using Fixtures::whyNot;
using namespace Qt::StringLiterals;

// The environment of a program whose home is `home`, never the person's.
[[nodiscard]] inline QProcessEnvironment homeAt(const QString &home, const QString &path) {
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const char *folder : {"config", "data", "cache", "state", "runtime"})
        QDir().mkpath(QDir(home).filePath(QString::fromLatin1(folder)));
    environment.insert(u"HOME"_s, home);
    environment.insert(u"XDG_CONFIG_HOME"_s, home + u"/config"_s);
    environment.insert(u"XDG_DATA_HOME"_s, home + u"/data"_s);
    environment.insert(u"XDG_CACHE_HOME"_s, home + u"/cache"_s);
    environment.insert(u"XDG_STATE_HOME"_s, home + u"/state"_s);
    environment.insert(u"XDG_RUNTIME_DIR"_s, home + u"/runtime"_s);
    environment.insert(u"DBUS_SESSION_BUS_ADDRESS"_s, u"unix:path="_s + home + u"/no-bus"_s);
    environment.insert(u"PATH"_s, path);
    for (const char *variable : {"STATE_DIRECTORY", "RUNTIME_DIRECTORY", "CREDENTIALS_DIRECTORY", "SSH_AUTH_SOCK", "SSH_ASKPASS"})
        environment.remove(QString::fromLatin1(variable));
    return environment;
}

// The hub's sshd, played by a stand-in for ssh. Without a key it is the
// person's own access, a shell there; with one (-i), only the command on that
// key's line in authorized_keys runs, with what the client asked for in
// SSH_ORIGINAL_COMMAND, and a key that isn't there is turned away.
[[nodiscard]] inline QByteArray standInSshd(const QString &hubHome) {
    const QByteArray home = hubHome.toUtf8();
    return "key=\n"
           "keyless=\n"
           "while [ \"$1\" != \"--\" ]; do\n"
           "  if [ \"$1\" = -i ]; then key=\"$2\"; shift; fi\n"
           "  if [ \"$1\" = PreferredAuthentications=none ]; then keyless=1; fi\n"
           "  shift\n"
           "done\n"
           "shift; shift\n"
           "export HOME='"
           + home + "' XDG_CONFIG_HOME='" + home + "/config' XDG_DATA_HOME='" + home + "/data' XDG_CACHE_HOME='" + home
           + "/cache' XDG_STATE_HOME='" + home + "/state' XDG_RUNTIME_DIR='" + home
           + "/runtime' DBUS_SESSION_BUS_ADDRESS='unix:path=" + home
           + "/no-bus'\n"
             // Tailscale SSH lets anyone of the tailnet in, whatever key or none, and runs what was asked;
             // sshd turns away whoever shows nothing.
             "[ ! -e \"$HOME/tailscale-ssh\" ] || exec sh -c \"$1\"\n"
             "[ -z \"$keyless\" ] || { echo 'Permission denied (publickey).' >&2; exit 255; }\n"
             "[ -n \"$key\" ] || exec sh -c \"$1\"\n"
             "blob=$(cut -d' ' -f2 \"$key.pub\")\n"
             "line=$(sed 's/$/ /' \"$HOME/.ssh/authorized_keys\" 2>/dev/null | grep -F \" $blob \")\n"
             "[ -n \"$line\" ] || { echo 'Permission denied (publickey).' >&2; exit 255; }\n"
             "command=$(printf '%s\\n' \"$line\" | sed -n 's/^restrict,command=\"\\([^\"]*\\)\" .*/\\1/p')\n"
             "[ -n \"$command\" ] || { echo 'Not a forced command.' >&2; exit 255; }\n"
             "export SSH_ORIGINAL_COMMAND=\"$1\"\n"
             "exec sh -c \"$command\"\n";
}

// A person's computer ("here", or another person's) and their hub ("there").
struct Computers {
    QTemporaryDir dir;
    QString path;

    Computers() {
        QDir().mkpath(dir.filePath(u"bin"_s));
        Fixtures::script(dir.filePath(u"bin/ssh"_s), standInSshd(hubHome()));
        path = dir.filePath(u"bin"_s) + ':' + QFileInfo(QString::fromLatin1(OMABOOK_BINARY)).absolutePath() + ':'
               + qEnvironmentVariable("PATH");
        QDir().mkpath(hubHome() + u"/.ssh"_s);
    }

    // A key the hub user put there themselves, a line as sshd reads it.
    [[nodiscard]] QByteArray someoneElsesKey() const {
        const auto key = SshKey::generate(dir.filePath(u"someone"_s), u"someone@elsewhere"_s);
        return key ? (SshKey::line(*key) + u" someone@elsewhere\n"_s).toUtf8() : QByteArray();
    }

    [[nodiscard]] QString hubHome() const { return dir.filePath(u"there"_s); }
    [[nodiscard]] QString home(const QString &name) const { return dir.filePath(name); }
    [[nodiscard]] QString authorizedKeys() const { return hubHome() + u"/.ssh/authorized_keys"_s; }
    [[nodiscard]] QString keyOf(const QString &name) const { return home(name) + u"/data/omabook/hubs/key"_s; }

    [[nodiscard]] QStringList keyLines() const {
        QFile file(authorizedKeys());
        if (!file.open(QIODevice::ReadOnly))
            return {};
        return QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts);
    }

    // The key file of the person at home `name`, where its omabook keeps it.
    [[nodiscard]] QString personFile(const QString &name) const { return home(name) + u"/data/omabook/person.key"_s; }

    // Runs `program` with `arguments` at home `name`; its exit code, and what it printed.
    [[nodiscard]] std::pair<int, QString> run(const QString &name, const QString &program, const QStringList &arguments,
                                              const QByteArray &input = {}) const {
        QProcess process;
        process.setProcessEnvironment(homeAt(home(name), path));
        process.start(program, arguments);
        process.write(input);
        process.closeWriteChannel();
        if (!process.waitForFinished(60000))
            return {-1, u"still running"_s};
        return {process.exitCode(), QString::fromUtf8(process.readAllStandardOutput() + process.readAllStandardError())};
    }

    [[nodiscard]] std::pair<int, QString> omabook(const QString &name, const QStringList &arguments) const {
        return run(name, QString::fromLatin1(OMABOOK_BINARY), arguments);
    }

    // What a client of `name`'s asking with its hub key gets: the session, whatever it asks for.
    [[nodiscard]] std::pair<int, QString> withKey(const QString &name, const QString &command, const QByteArray &input) const {
        return run(name, dir.filePath(u"bin/ssh"_s), {u"-i"_s, keyOf(name), u"--"_s, u"hub"_s, command}, input);
    }
};

[[nodiscard]] inline QList<QJsonObject> answers(const QString &printed) {
    QList<QJsonObject> objects;
    for (const QString &line : printed.split('\n', Qt::SkipEmptyParts))
        objects << QJsonDocument::fromJson(line.toUtf8()).object();
    return objects;
}

inline const QByteArray hello = R"({"request": "hello", "protocol": 1})"
                                "\n";

// A computer's key, signed for linking by `person`.
[[nodiscard]] inline HubComputers::Asked asking(const QString &name, const QString &key, const Person &person) {
    const Person::Signature signature = person.sign(Crypto::bytes(HubComputers::linkMessage(name, key)));
    return {.name = name,
            .key = key,
            .identity = person.id(),
            .signature = QString::fromLatin1(
                Crypto::toByteArray(signature).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals))};
}

// A hub's daemon, `omabook hub run`, started with its home at `home` and
// keeping a library of one book's file (`title`, none when empty) called
// home; why not, when it doesn't answer.
[[nodiscard]] inline QString startDaemon(QProcess &daemon, const QString &home, const QString &title = {}) {
    const QString folder = home + u"/libraries"_s;
    {
        Library library(folder + u"/home"_s);
        if (!library.open())
            return u"no library made for the hub"_s;
        if (!title.isEmpty()
            && (!Fixtures::epub(home + u"/"_s + title + u".epub"_s, title) || library.add(home + u"/"_s + title + u".epub"_s).id <= 0))
            return u"no book in the hub's library"_s;
    }
    daemon.setProcessChannelMode(QProcess::MergedChannels);
    daemon.setProcessEnvironment(homeAt(home, qEnvironmentVariable("PATH")));
    daemon.start(QString::fromLatin1(OMABOOK_BINARY), {u"hub"_s, u"run"_s, u"--libraries"_s, folder});
    QByteArray said;
    if (QTest::qWaitFor(
            [&] {
                said += daemon.readAll();
                return said.contains("takes requests at") || daemon.state() == QProcess::NotRunning;
            },
            30000)
        && daemon.state() == QProcess::Running)
        return {};
    return u"the hub's daemon didn't start: "_s + QString::fromUtf8(said);
}

inline void stop(QProcess &daemon) {
    daemon.terminate();
    if (!daemon.waitForFinished(10000))
        daemon.kill();
    daemon.waitForFinished(5000);
}

// A port nothing listens at now.
[[nodiscard]] inline quint16 freePort() {
    QTcpServer server;
    return server.listen(QHostAddress::LocalHost) ? server.serverPort() : 0;
}

// A hub reached through a real sshd, the test's own (#180): its host key, its
// user (by the passwd stand-in preloaded into sshd and ssh, where the
// container's user has none), that user's home, a free port and two linked
// computers' keys, laptop and desktop, all in a temporary folder. Its log
// is sshd's, and the session's in the hub's log.
struct RealHub {
    QTemporaryDir dir;
    QString home = dir.filePath(u"home"_s);
    QString sshd = QStandardPaths::findExecutable(u"sshd"_s, {u"/usr/sbin"_s, u"/usr/bin"_s, u"/usr/local/sbin"_s});
    QString ssh = QStandardPaths::findExecutable(u"ssh"_s);
    QString agent = QStandardPaths::findExecutable(u"ssh-agent"_s, {u"/usr/sbin"_s, u"/usr/bin"_s, u"/usr/local/bin"_s});
    QString env = QStandardPaths::findExecutable(u"env"_s);
    HubComputers computers{home + u"/state/omabook-hub"_s,
                           home + u"/.ssh/authorized_keys"_s,
                           {env, u"HOME="_s + home, u"XDG_STATE_HOME="_s + home + u"/state"_s, u"XDG_RUNTIME_DIR="_s + home + u"/runtime"_s,
                            u"XDG_CONFIG_HOME="_s + home + u"/config"_s, u"XDG_DATA_HOME="_s + home + u"/data"_s,
                            u"DBUS_SESSION_BUS_ADDRESS=unix:path="_s + home + u"/no-bus"_s,
                            QFileInfo(QString::fromLatin1(OMABOOK_BINARY)).absoluteFilePath()}};
    quint16 port = 0;
    QProcess server;
    QProcess agentProcess;

    RealHub() { server.setProcessChannelMode(QProcess::MergedChannels); }
    RealHub(const RealHub &) = delete;
    RealHub &operator=(const RealHub &) = delete;
    RealHub(RealHub &&) = delete;
    RealHub &operator=(RealHub &&) = delete;
    ~RealHub() {
        for (QProcess *process : {&server, &agentProcess}) {
            process->kill();
            process->waitForFinished(5000);
        }
    }

    [[nodiscard]] bool found() const { return !sshd.isEmpty() && !ssh.isEmpty() && !agent.isEmpty() && !env.isEmpty(); }

    // sshd, ssh and ssh-agent see the test's user, with its home here.
    [[nodiscard]] QProcessEnvironment environment() const {
        QProcessEnvironment environment = homeAt(dir.filePath(u"client"_s), qEnvironmentVariable("PATH"));
        environment.insert(u"LD_PRELOAD"_s, QString::fromLatin1(HUBLINK_PASSWD));
        environment.insert(u"HUBLINK_PASSWD_NAME"_s, u"hubtest"_s);
        environment.insert(u"HUBLINK_PASSWD_HOME"_s, home);
        return environment;
    }

    [[nodiscard]] QString fingerprint(const QString &computer) const {
        const auto key = SshKey::publicOf(dir.filePath(computer));
        return key ? SshKey::fingerprint(*key) : QString();
    }

    // Links laptop and desktop, and starts sshd and an agent; why not, when not.
    [[nodiscard]] QString start() {
        const auto person = Person::generate();
        if (!person || !SshKey::generate(dir.filePath(u"host_key"_s), u"the test's sshd"_s))
            return u"no keys made"_s;
        for (const QString &computer : {u"laptop"_s, u"desktop"_s}) {
            const auto key = SshKey::generate(dir.filePath(computer), computer);
            if (!key)
                return whyNot(key);
            if (const auto linked = computers.link(asking(computer, SshKey::line(*key), *person)); !linked)
                return whyNot(linked);
        }
        port = freePort();
        const QString config = u"Port %1\nListenAddress 127.0.0.1\nHostKey %2\nPidFile none\nUsePAM no\nStrictModes no\n"
                               "PasswordAuthentication no\nKbdInteractiveAuthentication no\nPubkeyAuthentication yes\n"
                               "AuthorizedKeysFile %3\nLogLevel DEBUG1\n"_s.arg(QString::number(port), dir.filePath(u"host_key"_s),
                                                                                home + u"/.ssh/authorized_keys"_s);
        if (port == 0 || !Fixtures::write(dir.filePath(u"sshd_config"_s), config.toUtf8()))
            return u"no port, or no sshd_config"_s;
        server.setProcessEnvironment(environment());
        server.start(sshd, {u"-D"_s, u"-E"_s, dir.filePath(u"sshd.log"_s), u"-f"_s, dir.filePath(u"sshd_config"_s)});
        // Heard of as started first, as the agent (#340).
        const bool listening =
            server.waitForStarted(10000)
            && QTest::qWaitFor([this] { return sshdLog().contains(u"listening on"_s) || server.state() == QProcess::NotRunning; }, 10000);
        if (!listening || server.state() != QProcess::Running)
            return u"sshd didn't start: "_s + howItIs(server) + sshdLog();
        return {};
    }

    // An agent of the test's own, for a client to try to forward; why not, when not.
    [[nodiscard]] QString startAgent() {
        agentProcess.setProcessChannelMode(QProcess::MergedChannels);
        agentProcess.setProcessEnvironment(environment());
        agentProcess.start(agent, {u"-D"_s, u"-a"_s, agentSocket()});
        // Heard of as started first: on a loaded computer the socket can be there while Qt still says it is
        // starting, which is not running (#340).
        if (agentProcess.waitForStarted(20000)
            && QTest::qWaitFor([this] { return QFileInfo::exists(agentSocket()) || agentProcess.state() == QProcess::NotRunning; }, 20000)
            && agentProcess.state() == QProcess::Running)
            return {};
        return u"ssh-agent didn't start: "_s + howItIs(agentProcess);
    }

    [[nodiscard]] QString agentSocket() const { return dir.filePath(u"agent.sock"_s); }

    // What ssh is given to reach the hub with `computer`'s key, `options` before the host and `command` after it.
    [[nodiscard]] QStringList arguments(const QString &computer, const QStringList &options, const QString &command) const {
        QStringList arguments{u"-F"_s, u"/dev/null"_s,
                              u"-p"_s, QString::number(port),
                              u"-o"_s, u"BatchMode=yes"_s,
                              u"-o"_s, u"StrictHostKeyChecking=no"_s,
                              u"-o"_s, u"UserKnownHostsFile=/dev/null"_s,
                              u"-o"_s, u"GlobalKnownHostsFile=/dev/null"_s,
                              u"-o"_s, u"IdentityAgent=none"_s,
                              u"-o"_s, u"LogLevel=ERROR"_s,
                              u"-i"_s, dir.filePath(computer),
                              u"-o"_s, u"IdentitiesOnly=yes"_s};
        // ssh keeps the first value of an option: the attempt's own come first.
        arguments = options + arguments;
        arguments << u"hubtest@127.0.0.1"_s;
        if (!command.isEmpty())
            arguments << command;
        return arguments;
    }

    // ssh to the hub with `computer`'s key, `options` before the host and `command` after it.
    [[nodiscard]] std::pair<int, QString> client(const QString &computer, const QStringList &options, const QString &command,
                                                 const QByteArray &input) {
        QProcess process;
        process.setProcessEnvironment(environment());
        process.start(ssh, arguments(computer, options, command));
        process.write(input);
        process.closeWriteChannel();
        const bool ended = process.waitForFinished(30000);
        if (!ended)
            process.kill();
        return {ended ? process.exitCode() : -1, QString::fromUtf8(process.readAllStandardOutput() + process.readAllStandardError())};
    }

    // What sshd and its sessions wrote (-E): the hub's sshd log.
    [[nodiscard]] QString sshdLog() const {
        QFile file(dir.filePath(u"sshd.log"_s));
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }

    // The hub's own log, where the session writes.
    [[nodiscard]] QList<Log::Entry> log() const { return Log::read({.lines = 1000}, home + u"/state/omabook-hub"_s); }
    [[nodiscard]] bool logged(const QString &words) const {
        return std::ranges::any_of(log(), [&words](const Log::Entry &entry) { return entry.message.contains(words); });
    }
    [[nodiscard]] QString logLines() const {
        QStringList lines;
        for (const Log::Entry &entry : log())
            lines << entry.level + u" "_s + entry.message;
        return lines.join('\n');
    }
};

} // namespace HubReal
