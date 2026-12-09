#include "scansettlecommands.h"

#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonObject>
#include <array>
#include <cstdio>
#include <expected>
#include <memory>

#include "clioutput.h"
#include "graph.h"
#include "library.h"
#include "numberoptions.h"
#include "scanprint.h"
#include "scans.h"
#include "scansettling.h"
#include "settings.h"

using namespace Qt::StringLiterals;
using CliOutput::fail;
using CliOutput::print;
using CliOutput::printJson;

namespace {

using Scans::Finding;

[[nodiscard]] std::expected<std::unique_ptr<Library>, QString> openLibrary(const QCommandLineParser &parser) {
    auto library = std::make_unique<Library>(parser.isSet("library") ? parser.value("library") : Settings().libraryPath());
    library->onBringingUpToDate([](const QString &said) { print(stderr, said); });
    QString error;
    if (!library->open(&error))
        return std::unexpected(error);
    return library;
}

// What a finding can have become, as --state names it.
constexpr std::array states{"added"_L1, "waiting"_L1, "dismissed"_L1};
// How a spine's finding was added, as --added-as names it (#385).
constexpr std::array addedAs{"read"_L1, "catalog"_L1};

// Whether a finding is one --state and --added-as ask for.
[[nodiscard]] bool asked(const QCommandLineParser &parser, const QJsonObject &finding) {
    if (parser.isSet("state") && finding.value("state").toString() != parser.value("state"))
        return false;
    return !parser.isSet("added-as") || finding.value("added_as").toString() == parser.value("added-as");
}

// omabook scan findings <scan> [--state <state>]: the scan's findings, of one state when it is named.
int findings(const QCommandLineParser &parser, const QStringList &words) {
    if (words.size() != 1)
        return fail(u"Say which scan: omabook scan findings <scan> (omabook scan list has their numbers)."_s);
    if (const auto why = Numbers::notNumbers({words.first()}))
        return fail(*why);
    const QString state = parser.value("state");
    if (parser.isSet("state") && !std::ranges::contains(states, state))
        return fail(u"A finding is added, waiting or dismissed, not “%1”."_s.arg(state));
    if (parser.isSet("added-as") && !std::ranges::contains(addedAs, parser.value("added-as")))
        return fail(u"A spine is added as read or with a catalog's details (catalog), not “%1”."_s.arg(parser.value("added-as")));
    const auto library = openLibrary(parser);
    if (!library)
        return fail(library.error());
    const auto scan = Scans::scan(**library, words.first().toLongLong());
    if (!scan)
        return fail(Failure(Failure::Code::NoSuchScan, {words.first()}).text());
    QJsonArray listed;
    for (const Finding &finding : scan->findings) {
        if (!asked(parser, finding.toJson()))
            continue;
        listed << ScanPrint::findingJson(**library, finding);
        if (!parser.isSet("json"))
            print(stdout, ScanPrint::line(**library, finding));
    }
    if (parser.isSet("json"))
        printJson(QJsonObject{{"scan", scan->id}, {"open", scan->open()}, {"findings", listed}});
    return 0;
}

// omabook scan dismiss <finding>...: every finding named is checked before any is dismissed.
int dismiss(const QCommandLineParser &parser, const QStringList &words) {
    if (words.isEmpty())
        return fail(u"Say which findings: omabook scan dismiss <finding>... (omabook scan findings <scan> has their numbers)."_s);
    if (const auto why = Numbers::notNumbers(words))
        return fail(*why);
    const auto library = openLibrary(parser);
    if (!library)
        return fail(library.error());
    for (const QString &word : words) {
        const auto finding = Scans::finding(**library, word.toLongLong());
        if (!finding)
            return fail(Failure(Failure::Code::NoSuchFinding, {word}).text());
        if (finding->state != Finding::State::Waiting)
            return fail(Failure(Failure::Code::FindingNotWaiting, {word}).text());
    }
    QJsonArray dismissed;
    for (const QString &word : words) {
        const auto finding = Scans::dismiss(**library, word.toLongLong());
        if (!finding)
            return fail(finding.error().text());
        dismissed << ScanPrint::findingJson(**library, *finding);
        if (!parser.isSet("json"))
            print(stdout, u"Dismissed finding %1."_s.arg(finding->id));
    }
    if (parser.isSet("json"))
        printJson(QJsonObject{{"findings", dismissed}});
    return 0;
}

// omabook scan moved|second <finding>...: what waits as moved, or a second
// copy, answered (#399); every finding named is checked before any is.
int answer(const QCommandLineParser &parser, const QStringList &words, ScanSettling::Answer given) {
    const QString what = given == ScanSettling::Answer::Moved ? u"moved"_s : u"second"_s;
    if (words.isEmpty())
        return fail(u"Say which findings: omabook scan %1 <finding>... (omabook scan findings <scan> has their numbers)."_s.arg(what));
    if (const auto why = Numbers::notNumbers(words))
        return fail(*why);
    const auto library = openLibrary(parser);
    if (!library)
        return fail(library.error());
    for (const QString &word : words) {
        const auto finding = Scans::finding(**library, word.toLongLong());
        if (!finding)
            return fail(Failure(Failure::Code::NoSuchFinding, {word}).text());
        if (finding->state != Finding::State::Waiting)
            return fail(Failure(Failure::Code::FindingNotWaiting, {word}).text());
        if (finding->why != Finding::Why::Moved)
            return fail(Failure(Failure::Code::FindingNotWaiting, {word}).text());
    }
    QJsonArray answered;
    for (const QString &word : words) {
        const auto settled = ScanSettling::answer(**library, word.toLongLong(), given);
        if (!settled)
            return fail(settled.error().text());
        Graph(**library).bookNode(settled->book); // how the book is held, as the graph says it
        answered << ScanPrint::findingJson(**library, settled->finding);
        if (!parser.isSet("json"))
            print(stdout, ScanPrint::line(**library, settled->finding));
    }
    if (parser.isSet("json"))
        printJson(QJsonObject{{"findings", answered}});
    return 0;
}

// What was typed of a finding, from the options; or why they say nothing that can be looked up.
[[nodiscard]] std::expected<ScanSettling::Typed, QString> typed(const QCommandLineParser &parser) {
    if (parser.isSet("isbn") == parser.isSet("title"))
        return std::unexpected(u"Say what the finding is: its ISBN (--isbn) or its title (--title, with --author when you know it)."_s);
    if (parser.isSet("isbn")) {
        if (parser.isSet("author") || parser.isSet("as-typed"))
            return std::unexpected(u"--author and --as-typed go with a title, not with an ISBN."_s);
        return ScanSettling::Isbn{.isbn = parser.value("isbn")};
    }
    return ScanSettling::Title{.title = parser.value("title"), .authors = parser.values("author"), .asTyped = parser.isSet("as-typed")};
}

// omabook scan correct <finding> --isbn <isbn> | --title <title> [--author <author>]... [--as-typed].
int correct(const QCommandLineParser &parser, const QStringList &words) {
    if (words.size() != 1)
        return fail(u"Say which finding: omabook scan correct <finding> --isbn <isbn>, or --title <title> [--author <author>]."_s);
    if (const auto why = Numbers::notNumbers({words.first()}))
        return fail(*why);
    const auto what = typed(parser);
    if (!what)
        return fail(what.error());
    const auto library = openLibrary(parser);
    if (!library)
        return fail(library.error());
    const auto settled = ScanSettling::correct(**library, words.first().toLongLong(), *what);
    if (!settled)
        return fail(settled.error().text());
    for (const QString &problem : settled->problems)
        print(stderr, problem);
    const Finding &finding = settled->finding;
    const bool added = finding.state == Finding::State::Added;
    if (added)
        Graph(**library).bookNode(settled->book); // how the book is held, as the graph says it
    if (parser.isSet("json")) {
        QJsonObject answer{{"finding", ScanPrint::findingJson(**library, finding)}};
        if (added)
            answer.insert("new_book", settled->newBook);
        printJson(answer);
    } else {
        print(stdout, ScanPrint::line(**library, finding));
    }
    return 0;
}

// omabook scan close <scan>: what still waits is dismissed, and the scan is said as it then is.
int close(const QCommandLineParser &parser, const QStringList &words) {
    if (words.size() != 1)
        return fail(u"Say which scan: omabook scan close <scan> (omabook scan list has their numbers)."_s);
    if (const auto why = Numbers::notNumbers({words.first()}))
        return fail(*why);
    const auto library = openLibrary(parser);
    if (!library)
        return fail(library.error());
    const auto closed = Scans::close(**library, words.first().toLongLong());
    if (!closed)
        return fail(closed.error().text());
    ScanPrint::say(**library, *closed, parser.isSet("json"));
    return 0;
}

} // namespace

void ScanSettleCommands::addOptions(QCommandLineParser &parser) {
    parser.addOption({"state", "findings: only those that are added, waiting or dismissed.", "state"});
    parser.addOption({"added-as",
                      "findings: only the spines added as read (read), or those whose new book was given a catalog's "
                      "description, cover and language (catalog).",
                      "how"});
    parser.addOption({"isbn", "correct: the finding's ISBN, as on the book; it is looked up as omabook isbn looks one up.", "isbn"});
    parser.addOption({"title",
                      "correct: the finding's title. It is the library's own book of that title when there is one; else the "
                      "catalogs are asked, and their answer is taken when they know one book by it.",
                      "title"});
    parser.addOption({"author", "correct: an author of the title, to tell it from another book of that title; may be repeated.", "name"});
    parser.addOption({"as-typed", "correct: ask no catalog; a title the library has not becomes a new book exactly as typed."});
}

std::optional<int> ScanSettleCommands::run(const QCommandLineParser &parser, const QStringList &words) {
    const QString what = words.value(0);
    if (what == "findings"_L1)
        return findings(parser, words.mid(1));
    if (what == "dismiss"_L1)
        return dismiss(parser, words.mid(1));
    if (what == "correct"_L1)
        return correct(parser, words.mid(1));
    if (what == "close"_L1)
        return close(parser, words.mid(1));
    if (what == "moved"_L1)
        return answer(parser, words.mid(1), ScanSettling::Answer::Moved);
    if (what == "second"_L1)
        return answer(parser, words.mid(1), ScanSettling::Answer::Second);
    return std::nullopt;
}
