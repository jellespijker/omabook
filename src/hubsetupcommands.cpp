#include "hubsetupcommands.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <cstdio>
#include <expected>
#include <functional>
#include <print>
#include <tuple>

#include "destinationcommands.h"

using namespace Qt::StringLiterals;

namespace {

void printLine(FILE *stream, const QString &text) {
    std::println(stream, "{}", qPrintable(text));
    std::ignore = fflush(stream); // Nothing better to do when the terminal is gone.
}

int failLine(const QString &why) {
    printLine(stderr, why);
    return 1;
}

void printJson(const QJsonObject &answer) {
    printLine(stdout, QString::fromUtf8(QJsonDocument(answer).toJson(QJsonDocument::Indented)).trimmed());
}

[[nodiscard]] QStringList namesIn(const QJsonArray &array) {
    QStringList names;
    for (const auto &name : array)
        names << name.toString();
    return names;
}

// A question answered at the terminal: yes only for a y.
[[nodiscard]] bool confirmed(const QString &question) {
    std::print(stdout, "{} [y/N] ", qPrintable(question));
    std::ignore = fflush(stdout);
    QFile input;
    return input.open(stdin, QIODevice::ReadOnly) && QString::fromUtf8(input.readLine()).trimmed().startsWith(u'y', Qt::CaseInsensitive);
}

// A request asked, with how it went printed: the answer, or 1 when it was refused.
struct Asked {
    QString host;
    HubClient::Ask ask;
    bool json = false; // --json: the answer as the hub gave it

    [[nodiscard]] std::expected<QJsonObject, int> operator()(const QJsonObject &request) const {
        const auto answer = HubClient::asked(host, ask, request);
        if (!answer)
            return std::unexpected(failLine(answer.error().text()));
        return *answer;
    }
};

void printLibraries(const QJsonObject &answer) {
    printLine(stdout, u"The hub keeps these libraries:"_s);
    for (const auto &library : answer["libraries"_L1].toArray())
        printLine(stdout, u"  %1 (%2 books)"_s.arg(library["name"_L1].toString(), QString::number(library["books"_L1].toInteger())));
    if (const QStringList aside = namesIn(answer["aside"_L1].toArray()); !aside.isEmpty())
        printLine(stdout, u"Set aside, kept no more: %1"_s.arg(aside.join(u", "_s)));
    if (const QJsonObject last = answer["changes"_L1].toArray().first().toObject(); !last.isEmpty())
        printLine(stdout, u"Last changed by %1 at %2."_s.arg(last["computer"_L1].toString(), last["at"_L1].toString()));
}

// omabook hub libraries [make|aside|keep <name>] [<host>]
int libraries(QStringList words, const QCommandLineParser &parser, const std::function<HubClient::Ask(const QString &)> &ask) {
    static const QMap<QString, QJsonObject> verbs{{u"make"_s, {{"request", "library-make"}}},
                                                  {u"aside"_s, {{"request", "library-keep"}, {"keep", false}}},
                                                  {u"keep"_s, {{"request", "library-keep"}, {"keep", true}}}};
    QJsonObject request{{"request", "libraries"}};
    if (verbs.contains(words.value(0))) {
        request = verbs.value(words.takeFirst());
        if (words.isEmpty())
            return failLine(u"Usage: omabook hub libraries make|aside|keep <name> [<host>]"_s);
        request.insert("name"_L1, words.takeFirst());
    }
    if (words.size() > 1)
        return failLine(u"Usage: omabook hub libraries [make|aside|keep <name>] [<host>]"_s);
    const QString host = words.value(0);
    const Asked asked{.host = host, .ask = ask(host), .json = parser.isSet(u"json"_s)};
    const auto answer = asked(request);
    if (!answer)
        return answer.error();
    if (asked.json)
        printJson(*answer);
    else
        printLibraries(*answer);
    return 0;
}

// What `omabook hub work` was told to change, as work-set takes it.
[[nodiscard]] std::expected<QJsonObject, QString> workChange(QStringList &words) {
    const QString verb = words.value(0);
    if (verb == "on"_L1 || verb == "off"_L1 || verb == "resume"_L1) {
        words.removeFirst();
        return verb == "resume"_L1 ? QJsonObject{{"request", "work-set"}, {"pause_hours", 0}}
                                   : QJsonObject{{"request", "work-set"}, {"on", verb == "on"_L1}};
    }
    if (verb != "pause"_L1 && verb != "cover"_L1)
        return QJsonObject{{"request", "work"}};
    words.removeFirst();
    const QString given = words.isEmpty() ? QString() : words.takeFirst();
    bool number = false;
    if (verb == "pause"_L1 && given.toInt(&number) > 0 && number)
        return QJsonObject{{"request", "work-set"}, {"pause_hours", given.toInt()}};
    if (verb == "cover"_L1 && !given.isEmpty())
        return QJsonObject{
            {"request", "work-set"},
            {"libraries", given == "all"_L1 ? QJsonArray() : QJsonArray::fromStringList(given.split(u',', Qt::SkipEmptyParts))}};
    return std::unexpected(u"Usage: omabook hub work [on|off|pause <hours>|resume|cover all|<library>,...] [<host>]"_s);
}

void printWorkChoice(const QJsonObject &answer) {
    const QJsonObject choice = answer.contains("choice"_L1) ? answer["choice"_L1].toObject() : answer;
    const QString line = workChoiceLine(choice);
    printLine(stdout, line.isEmpty() ? u"Background work: on, for every library."_s : line);
    if (answer.contains("waiting"_L1))
        printLine(stdout, u"Books waiting for their graph: %1."_s.arg(answer["waiting"_L1].toInteger()));
}

// omabook hub work [on|off|pause <hours>|resume|cover ...] [<host>]
int work(QStringList words, const QCommandLineParser &parser, const std::function<HubClient::Ask(const QString &)> &ask) {
    auto request = workChange(words);
    if (!request)
        return failLine(request.error());
    if (words.size() > 1)
        return failLine(u"Usage: omabook hub work [on|off|pause <hours>|resume|cover all|<library>,...] [<host>]"_s);
    const QString host = words.value(0);
    const Asked asked{.host = host, .ask = ask(host), .json = parser.isSet(u"json"_s)};
    auto answer = asked(*request);
    if (answer && answer->contains("applied"_L1) && !answer->value("applied"_L1).toBool()) {
        const QJsonObject confirm = answer->value("confirm"_L1).toObject();
        printLine(stdout, u"Books that would wait: %1. The hub would send up to about %2 characters of them, in %3 requests, to %4."_s.arg(
                              QString::number(confirm["books"_L1].toInteger()), QString::number(confirm["characters"_L1].toInteger()),
                              QString::number(confirm["requests"_L1].toInteger()), confirm["to"_L1].toString()));
        if (!parser.isSet(u"yes"_s))
            return failLine(u"Nothing was changed. To allow this, run the same command with --yes."_s);
        request->insert("confirm"_L1, QJsonObject{{"books", confirm["books"_L1]}});
        answer = asked(*request);
        if (answer && !answer->value("applied"_L1).toBool(true))
            return failLine(u"More books came to wait meanwhile, so nothing was changed. Run the command again."_s);
    }
    if (!answer)
        return answer.error();
    if (asked.json)
        printJson(*answer);
    else
        printWorkChoice(*answer);
    return 0;
}

// A recovery key, shown this once, and nowhere kept by this computer.
void printKey(const QString &whose, const QString &key) {
    printLine(stdout, u"%1, shown this once:\n\n    %2\n\nKeep it away from the hub: printed, or in a password manager. "
                      "Without it nothing kept there can be restored."_s.arg(whose, key));
}

// How a nightly job last went, as its outcome says.
[[nodiscard]] QString lastOf(const QJsonObject &outcome) {
    if (!outcome.contains("ran"_L1))
        return u"not run yet"_s;
    if (outcome["done"_L1].toBool())
        return u"last done %1"_s.arg(outcome["ran"_L1].toString());
    return u"failed at %1: %2"_s.arg(outcome["ran"_L1].toString(), outcome["said"_L1].toString());
}

void printBackups(const QJsonObject &answer) {
    if (!answer["set_up"_L1].toBool()) {
        printLine(stdout, u"The hub's snapshots aren't set up: omabook hub backups setup <host> sets them up."_s);
        return;
    }
    printLine(stdout, u"Snapshots in %1, taken every night at %2:00."_s.arg(answer["repository"_L1].toString(),
                                                                            QString::number(answer["hour"_L1].toInt())));
    const QJsonObject jobs = answer["jobs"_L1].toObject();
    for (const QString &job : jobs.keys()) {
        const QJsonObject outcome = jobs[job].toObject();
        printLine(stdout, u"  %1: %2; next at %3"_s.arg(job, lastOf(outcome), outcome["due"_L1].toString()));
    }
    for (const auto &destination : answer["destinations"_L1].toArray())
        printLine(stdout, u"Destination %1 (%2): %3"_s.arg(destination["name"_L1].toString(), destination["kind"_L1].toString(),
                                                           destination["location"_L1].toString()));
    printLine(stdout, answer["backed_up"_L1].toBool() ? u"Backed up: three copies, two kinds of medium, one away from home."_s
                                                      : u"Not backed up yet: add a second disk and a place away from home."_s);
}

// The credentials a destination is added with, each from the environment or typed.
[[nodiscard]] QJsonObject credentialsOf(const QCommandLineParser &parser) {
    QJsonObject credentials;
    for (const QString &name : parser.values(u"credential"_s)) {
        const QByteArray value = qgetenv(qPrintable(name));
        credentials.insert(name, QString::fromUtf8(value.isEmpty() ? typedSecret(name) : value));
    }
    return credentials;
}

// The parts of a book a restore puts back: both, unless --details or --annotations says one.
[[nodiscard]] QJsonArray partsOf(const QCommandLineParser &parser) {
    const bool details = parser.isSet(u"details"_s);
    const bool annotations = parser.isSet(u"annotations"_s);
    QJsonArray parts;
    if (details || !annotations)
        parts << u"details"_s;
    if (annotations || !details)
        parts << u"annotations"_s;
    return parts;
}

// The request of a backups verb that takes its words (all of them given); empty when one is missing.
[[nodiscard]] std::expected<QJsonObject, QString> verbRequest(const QString &verb, const QStringList &given,
                                                              const QCommandLineParser &parser) {
    const auto at = [&given](qsizetype index) { return index < given.size() ? given.at(index) : QString(); };
    const QString first = at(0);
    const QString second = at(1);
    if (first.isEmpty())
        return std::unexpected(QString());
    if (verb == "hour"_L1)
        return QJsonObject{{"request", "backup-hour"}, {"hour", first.toInt()}};
    if (verb == "remove"_L1)
        return QJsonObject{{"request", "destination-remove"}, {"name", first}};
    if (verb == "snapshots"_L1)
        return QJsonObject{{"request", "backup-snapshots"}, {"library", first}};
    if (second.isEmpty())
        return std::unexpected(QString());
    if (verb == "diff"_L1)
        return QJsonObject{{"request", "backup-diff"}, {"library", first}, {"from", second}};
    if (verb == "add"_L1)
        return QJsonObject{{"request", "destination-add"}, {"name", first}, {"location", second}, {"credentials", credentialsOf(parser)}};
    if (at(2).isEmpty())
        return std::unexpected(QString());
    return QJsonObject{
        {"request", "backup-restore"}, {"library", first}, {"snapshot", second}, {"book", at(2)}, {"parts", partsOf(parser)}};
}

// The request a backups command makes; empty with how to use it when it's wrong.
[[nodiscard]] std::expected<QJsonObject, QString> backupRequest(QStringList &words, const QCommandLineParser &parser) {
    const QString verb = words.isEmpty() ? QString() : words.takeFirst();
    // How many words each verb takes before the host.
    static const QHash<QString, qsizetype> taken{{u"setup"_s, 0},     {u"hour"_s, 1}, {u"add"_s, 2},    {u"remove"_s, 1},
                                                 {u"snapshots"_s, 1}, {u"diff"_s, 2}, {u"restore"_s, 3}};
    if (!taken.contains(verb)) {
        if (!verb.isEmpty())
            words.prepend(verb);
        return QJsonObject{{"request", "backups"}};
    }
    if (verb == "setup"_L1)
        return QJsonObject{{"request", "backup-setup"}};
    const QStringList given = words.mid(0, taken.value(verb));
    words.remove(0, given.size());
    return verbRequest(verb, given, parser);
}

// What putting the book back would change, as the hub compares the snapshot with now, printed; 1 when there is nothing to.
[[nodiscard]] std::expected<void, int> changeOf(const Asked &asked, const QJsonObject &request) {
    const auto compared = asked({{"request", "backup-diff"}, {"library", request["library"_L1]}, {"from", request["snapshot"_L1]}});
    if (!compared)
        return std::unexpected(compared.error());
    for (const auto &book : compared->value("books"_L1).toObject().value("changed"_L1).toArray()) {
        if (book["id"_L1].toString() != request["book"_L1].toString())
            continue;
        printLine(stdout, u"%1, as it is now → as the snapshot holds it:"_s.arg(book["title"_L1].toString()));
        for (const auto &field : book["details"_L1].toArray())
            printLine(stdout, u"  %1: %2 → %3"_s.arg(field["field"_L1].toString(), field["after"_L1].toVariant().toString(),
                                                     field["before"_L1].toVariant().toString()));
        return {};
    }
    printLine(stderr, u"The book is as the snapshot holds it, or one of the two lacks it: nothing to put back."_s);
    return std::unexpected(1);
}

void printChanged(const QJsonObject &answer) {
    const QJsonArray changed = answer["books"_L1].toObject()["changed"_L1].toArray();
    if (changed.isEmpty())
        printLine(stdout, u"No book changed since."_s);
    for (const auto &book : changed)
        printLine(stdout, u"%1  %2"_s.arg(book["id"_L1].toString(), book["title"_L1].toString()));
}

// omabook hub backups [setup|hour <h>|add <name> <where>|remove <name>|snapshots <library>|restore <library> <snapshot> <book>] [<host>]
int backups(QStringList words, const QCommandLineParser &parser, const std::function<HubClient::Ask(const QString &)> &ask) {
    auto request = backupRequest(words, parser);
    if (!request || words.size() > 1)
        return failLine(
            u"Usage: omabook hub backups [setup | hour <0-23> | add <name> <where> [--credential NAME]... | remove <name> | "
            "snapshots <library> | diff <library> <snapshot> | restore <library> <snapshot> <book> [--details|--annotations] [--yes]] "
            "[<host>]"_s);
    const QString host = words.value(0);
    const Asked asked{.host = host, .ask = ask(host), .json = parser.isSet(u"json"_s)};
    if (request->value("request"_L1) == "backup-restore"_L1) {
        const auto change = changeOf(asked, *request);
        if (!change)
            return change.error();
        // As on this computer: said, and asked, before anything is put back.
        const QString question = u"Put back %1 of the book %2 in %3 as the snapshot %4 holds it, on the hub? A moment snapshot is "
                                 "taken first, to undo it with."_s.arg(
                                     namesIn(request->value("parts"_L1).toArray()).join(u" and "_s), request->value("book"_L1).toString(),
                                     request->value("library"_L1).toString(), request->value("snapshot"_L1).toString());
        if (!parser.isSet(u"yes"_s) && !confirmed(question))
            return failLine(u"Nothing was put back."_s);
        request->insert("confirmed"_L1, true);
    }
    const auto answer = asked(*request);
    if (!answer)
        return answer.error();
    if (asked.json) {
        printJson(*answer);
        return 0;
    }
    const QString key = answer->value("recovery_key"_L1).toString();
    if (request->value("request"_L1) == "backup-snapshots"_L1)
        for (const auto &snapshot : answer->value("snapshots"_L1).toArray())
            printLine(stdout, u"%1  %2  %3 %4"_s.arg(snapshot["id"_L1].toString().left(8), snapshot["time"_L1].toString(),
                                                     snapshot["kind"_L1].toString(), snapshot["reason"_L1].toString()));
    else if (request->value("request"_L1) == "backup-diff"_L1)
        printChanged(*answer);
    else if (request->value("request"_L1) == "backup-restore"_L1)
        printLine(stdout, u"Put back on the hub. Its moment snapshot from just before undoes it."_s);
    else
        printBackups(*answer);
    if (!key.isEmpty())
        printKey(request->value("request"_L1) == "backup-setup"_L1 ? u"The recovery key of the hub's snapshots"_s
                                                                   : u"The recovery key of %1"_s.arg(request->value("name"_L1).toString()),
                 key);
    return 0;
}

} // namespace

QString workChoiceLine(const QJsonObject &choice) {
    if (choice.isEmpty())
        return {};
    if (!choice["on"_L1].toBool(true))
        return u"Background work: switched off (omabook hub work on)."_s;
    const QStringList libraries = namesIn(choice["libraries"_L1].toArray());
    const QString covers = libraries.isEmpty() ? u"every library"_s : libraries.join(u", "_s);
    if (const QString until = choice["paused_until"_L1].toString(); !until.isEmpty())
        return u"Background work: paused until %1, for %2 (omabook hub work resume)."_s.arg(until, covers);
    return libraries.isEmpty() ? QString() : u"Background work: on, for %1."_s.arg(covers);
}

void addHubSetupOptions(QCommandLineParser &parser) {
    parser.addOption({u"credential"_s,
                      u"With backups add: a credential the destination needs (AWS_SECRET_ACCESS_KEY...), "
                      "from this command's environment or typed."_s,
                      u"NAME"_s});
    parser.addOption({u"details"_s, u"With backups restore: put back the book's details alone."_s});
    parser.addOption({u"annotations"_s, u"With backups restore: put back its annotations alone."_s});
}

bool isHubSetupCommand(const QString &what) { return what == "libraries"_L1 || what == "work"_L1 || what == "backups"_L1; }

int runHubSetupCommand(const QString &what, QStringList words, const QCommandLineParser &parser,
                       const std::function<HubClient::Ask(const QString &host)> &ask) {
    if (what == "libraries"_L1)
        return libraries(std::move(words), parser, ask);
    if (what == "work"_L1)
        return work(std::move(words), parser, ask);
    return backups(std::move(words), parser, ask);
}
