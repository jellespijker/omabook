#include "aiupdatecommands.h"

#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <expected>
#include <print>
#include <tuple>

#include "aiupdate.h"
#include "bookops.h"
#include "mcp.h"
#include "numberoptions.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

void printLine(FILE *stream, const QString &text) {
    std::println(stream, "{}", qPrintable(text));
    std::ignore = fflush(stream); // Nothing better to do when the terminal is gone.
}

void printJson(const QJsonObject &object) {
    printLine(stdout, QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Indented)).trimmed());
}

int fail(const QString &why) {
    printLine(stderr, why);
    return 1;
}

[[nodiscard]] std::expected<QList<qint64>, QString> numbers(const QStringList &words) {
    QList<qint64> books;
    for (const QString &word : words) {
        const auto number = Numbers::whole(word);
        if (!number)
            return std::unexpected(u"\"%1\" is not a book's number."_s.arg(word));
        books << *number;
    }
    return books;
}

[[nodiscard]] QList<qint64> idsOf(const QList<AiUpdate::Behind> &behind) {
    QList<qint64> books;
    for (const AiUpdate::Behind &one : behind)
        books << one.book;
    return books;
}

// `ai behind`: the books that are behind, and what each would gain.
int listBehind(const Library &library, const std::optional<QList<qint64>> &books, bool json) {
    const QList<AiUpdate::Behind> behind = AiUpdate::behind(library, books);
    if (json) {
        QJsonArray rows;
        for (const AiUpdate::Behind &one : behind)
            rows << one.toJson();
        printJson({{"books", rows}});
        return 0;
    }
    for (const AiUpdate::Behind &one : behind)
        printLine(stdout, u"%1\t%2\t%3"_s.arg(one.book).arg(one.title, one.gains.join(u' ')));
    printLine(stdout, behind.isEmpty()
                          ? u"Every book is up to date."_s
                          : u"%1 books are behind; see what it takes: omabook ai update --behind --estimate"_s.arg(behind.size()));
    return 0;
}

void printPlan(FILE *stream, const AiUpdate::Plan &plan) {
    for (const AiUpdate::Plan::Item &item : plan.items)
        printLine(stream, u"%1\t%2\t%3"_s.arg(item.book).arg(
                              item.title,
                              item.skipped.isEmpty() ? u"%1 requests: %2"_s.arg(item.requests).arg(item.gains.join(u' ')) : item.skipped));
    printLine(stream, u"%1 books, %2 requests, about %3 tokens."_s.arg(plan.books).arg(plan.requests).arg(plan.tokens()));
}

// The estimate first, always; sent only with --yes, and with --plan only
// when the estimate is still the one that was said yes to.
int update(Library &library, const QList<qint64> &books, const QCommandLineParser &parser) {
    const bool json = parser.isSet(u"json"_s);
    const AiUpdate::Plan plan = AiUpdate::plan(library, books);
    const bool yes = parser.isSet(u"yes"_s) && !parser.isSet(u"estimate"_s);
    if (parser.isSet(u"plan"_s) && parser.value(u"plan"_s) != plan.mark())
        return fail(u"What it would send has changed since that estimate, so nothing was sent. Ask for the estimate again."_s);
    if (!yes) {
        if (json) {
            printJson(plan.toJson());
        } else {
            printPlan(stdout, plan);
            if (!parser.isSet(u"estimate"_s) && plan.books > 0)
                printLine(stdout, u"Nothing was sent. To go ahead, add --yes."_s);
        }
        return 0;
    }
    if (!json)
        printPlan(stderr, plan);
    const auto ask = [](const AiRequest &request, QString *answer, QString *why) { return BookOps::ask(request, answer, why); };
    const AiUpdate::Done done =
        AiUpdate::run(library, plan, ask, {}, [json](int index, int total, const QString &title, const AiUpdate::Done &soFar) {
            if (!json)
                printLine(stderr, u"%1 of %2, %3: %4 requests so far"_s.arg(index + 1).arg(total).arg(title).arg(soFar.requests));
        });
    if (json) {
        printJson(done.toJson());
    } else {
        for (const QString &problem : done.problems)
            printLine(stderr, problem);
        printLine(stdout, u"%1 books in %2 requests: %3 events dated, %4 connections, %5 chapters described."_s.arg(done.books)
                              .arg(done.requests)
                              .arg(done.times)
                              .arg(done.connections)
                              .arg(done.chapters));
    }
    // Nothing at all could be asked: that is a failure.
    return done.requests == 0 && !done.problems.isEmpty() ? 1 : 0;
}

} // namespace

int runAiUpdateCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription(u"Books processed before an AI feature learned something new.\n\n"
                                     "  behind [<book>...]                 Which books are behind, and what each would gain\n"
                                     "  update <book>...|--behind          Say what bringing them up to date would send\n"
                                     "  update <book>...|--behind --yes    The same, and then do it; stop it and it goes on later"_s);
    parser.addHelpOption();
    parser.addOption({u"json"_s, u"Print the result as JSON."_s});
    parser.addOption({u"library"_s, u"Use the library in this folder instead of the current one."_s, u"folder"_s});
    parser.addOption({u"behind"_s, u"update: every book that is behind."_s});
    parser.addOption({u"estimate"_s, u"update: only say what it would send, without sending anything."_s});
    parser.addOption({u"yes"_s, u"update: send it, after saying what that is."_s});
    parser.addOption({u"plan"_s, u"update: only if the estimate is still this one (its \"plan\")."_s, u"mark"_s});
    parser.addPositionalArgument(u"command"_s, u"behind or update."_s);
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = u"omabook ai"_s;
    parser.process(rest);
    const QStringList words = parser.positionalArguments();
    const QString command = words.value(0);
    const auto named = numbers(words.mid(1));
    if (!named)
        return fail(named.error());
    Library library(parser.isSet(u"library"_s) ? parser.value(u"library"_s) : Settings().libraryPath());
    QString error;
    if (!library.open(&error))
        return fail(error);
    if (command == "behind"_L1)
        return listBehind(library, named->isEmpty() ? std::nullopt : std::optional(*named), parser.isSet(u"json"_s));
    if (command == "update"_L1 && named->isEmpty() == parser.isSet(u"behind"_s))
        return update(library, parser.isSet(u"behind"_s) ? idsOf(AiUpdate::behind(library)) : *named, parser);
    printLine(stderr, parser.helpText().trimmed());
    return 1;
}

namespace {

// "<book>..." or "--behind", as the arguments name them.
[[nodiscard]] QStringList chosen(const QJsonObject &arguments) {
    QStringList asked{u"ai"_s, u"update"_s};
    for (const auto &book : arguments.value("books"_L1).toArray())
        asked << QString::number(book.toInteger());
    if (asked.size() == 2)
        asked << u"--behind"_s;
    return asked;
}

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered = [] {
    using namespace Mcp;
    const QJsonObject books =
        list(u"The books' numbers; every book that is behind when none are given."_s, integer(u"A book's number."_s, 1));
    registerTool({u"ai_update_estimate"_s, u"Which books are behind the AI features"_s,
                  u"Books whose knowledge graph, chronology, connections or style description were made before the AI features "
                  "learned something new, what each would gain, and what bringing them up to date would send: requests, characters, "
                  "tokens, and \"plan\", which ai_update needs. Nothing is sent. Show the user the estimate and ask before "
                  "ai_update."_s,
                  schema({{u"books"_s, books}}), ReadOnly,
                  [](const QJsonObject &arguments) { return command(chosen(arguments) + QStringList{u"--estimate"_s}); }});
    registerTool({u"ai_update"_s, u"Bring books up to date with the AI features"_s,
                  u"Sends what ai_update_estimate said to the model Omabook is set up with, only after the user said yes to that "
                  "estimate: give its \"plan\", and the same books. Nothing past the place the user read to is sent, nothing "
                  "done by hand is changed, and a run cut short goes on where it stopped."_s,
                  schema({{u"books"_s, books}, {u"plan"_s, string(u"The \"plan\" of the estimate the user said yes to."_s)}}, {u"plan"_s}),
                  Changes,
                  [](const QJsonObject &arguments) {
                      return command(chosen(arguments) + QStringList{u"--yes"_s, u"--plan"_s, arguments.value("plan"_L1).toString()});
                  },
                  true});
    return true;
}();

} // namespace
