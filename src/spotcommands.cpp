#include "spotcommands.h"

#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonObject>
#include <algorithm>
#include <array>
#include <cstdio>
#include <expected>

#include "clioutput.h"
#include "library.h"
#include "settings.h"
#include "spots.h"

using namespace Qt::StringLiterals;

namespace {

// What the command was asked, its words after the verb, and where the answer goes.
struct Asked {
    const Library *library = nullptr;
    const QCommandLineParser *parser = nullptr;
    QStringList words;
    bool json = false;
};

// A spot as the command and the tools say it: what it is, and its "path".
[[nodiscard]] QJsonObject described(const SpotTree &tree, const Spot &spot) {
    QJsonObject object = spot.toJson();
    object.insert("path"_L1, tree.pathText(spot.id));
    return object;
}

// The spot words name, as SpotTree::find takes them; refused as it refuses.
[[nodiscard]] std::expected<Spot, int> spotNamed(const Asked &asked, const QString &said) {
    const auto found = SpotTree(*asked.library).find(said);
    if (!found)
        return std::unexpected(CliOutput::refuse(found.error(), asked.json, u"See omabook spots."_s));
    return *found;
}

// A spot as it is now, said as `line` says it with its path.
int answer(const Asked &asked, const std::expected<Spot, Failure> &done, const QString &line) {
    if (!done)
        return CliOutput::refuse(done.error(), asked.json);
    const SpotTree tree(*asked.library);
    if (asked.json)
        CliOutput::printJson(described(tree, *done));
    else
        CliOutput::print(stdout, line.arg(tree.pathText(done->id)));
    return 0;
}

int list(const Asked &asked) {
    const SpotTree tree(*asked.library);
    QJsonArray spots;
    for (const Spot &spot : tree.all()) {
        if (asked.json)
            spots << described(tree, spot);
        else
            CliOutput::print(stdout, tree.pathText(spot.id) + u'\t' + spot.id);
    }
    if (asked.json)
        CliOutput::printJson(QJsonObject{{"spots", spots}});
    return 0;
}

int add(const Asked &asked) {
    QString parent;
    if (const QString in = asked.parser->value("in"); !in.isEmpty()) {
        const auto found = spotNamed(asked, in);
        if (!found)
            return found.error();
        parent = found->id;
    }
    return answer(asked, Spots::add(*asked.library, asked.words.first(), parent), u"Added the spot %1."_s);
}

int rename(const Asked &asked) {
    const auto spot = spotNamed(asked, asked.words.first());
    if (!spot)
        return spot.error();
    return answer(asked, Spots::rename(*asked.library, spot->id, asked.words.last()), u"Renamed the spot: %1."_s);
}

int move(const Asked &asked) {
    const auto spot = spotNamed(asked, asked.words.first());
    if (!spot)
        return spot.error();
    QString into;
    if (!asked.parser->isSet("top")) {
        const auto found = spotNamed(asked, asked.parser->value("in"));
        if (!found)
            return found.error();
        into = found->id;
    }
    return answer(asked, Spots::move(*asked.library, spot->id, into), u"Moved the spot: %1."_s);
}

int remove(const Asked &asked) {
    const auto spot = spotNamed(asked, asked.words.first());
    if (!spot)
        return spot.error();
    const auto removed = Spots::remove(*asked.library, spot->id);
    if (!removed)
        return CliOutput::refuse(removed.error(), asked.json);
    const QString into = SpotTree(*asked.library).pathText(removed->into);
    if (asked.json) {
        QJsonObject object = removed->spot.toJson();
        object.insert("path"_L1, removed->path);
        object.insert("into"_L1, removed->into);
        object.insert("into_path"_L1, into);
        object.insert("copies"_L1, removed->copies);
        object.insert("spots"_L1, removed->spots);
        CliOutput::printJson(object);
    } else if (into.isEmpty()) {
        CliOutput::print(
            stdout, u"Removed the spot %1. What stood in it is now in no spot, and the spots in it are at the top."_s.arg(removed->path));
    } else {
        CliOutput::print(stdout, u"Removed the spot %1. What stood in it is now in %2."_s.arg(removed->path, into));
    }
    return 0;
}

// Each verb, how many words it takes after itself, and what it does; nothing for the list.
struct Verb {
    QLatin1StringView name;
    qsizetype words;
    int (*run)(const Asked &asked);
};
constexpr std::array verbs{Verb{.name = ""_L1, .words = 0, .run = list}, Verb{.name = "add"_L1, .words = 1, .run = add},
                           Verb{.name = "rename"_L1, .words = 2, .run = rename}, Verb{.name = "move"_L1, .words = 1, .run = move},
                           Verb{.name = "remove"_L1, .words = 1, .run = remove}};

void describe(QCommandLineParser &parser) {
    parser.setApplicationDescription(
        "List the spots your paper copies stand in, by their paths (Study > Left cabinet > Shelf 2), add one, rename one, move one "
        "or remove one. Spots are a tree of your own, of any depth and with any names: a room, a cabinet in it, a row in that, a "
        "box in the attic. A copy stands in one spot or in none: omabook copies set <copy> --spot \"Shelf 2\" puts it there, and "
        "omabook list spot:Study finds the books with a copy in Study or in any spot inside it.\n\n"
        "  add <path>            add a spot, and each spot above it in the path that is not there yet: add \"Study > Left cabinet\"\n"
        "                        adds Study too where there is none (--in puts the path inside another spot)\n"
        "  rename <spot> <name>  call a spot something else; every copy and spot in it then has that in its path\n"
        "  move <spot> --in <s>  put a spot inside another, with every spot and copy in it (--top puts it at the top)\n"
        "  remove <spot>         remove a spot: the copies and spots in it go to the spot above it, or at the top to no spot;\n"
        "                        no copy is removed\n\n"
        "A spot is named by its path, by the end of its path when that ends no other, or by its id.\n"
        "Spots stay on your own computers: they are in no collection you share or publish.");
    parser.addHelpOption();
    parser.addOption({"json", R"(Print the result as JSON; a refusal as {"error": why, "code": its code}.)"});
    parser.addOption({"library",
                      "Use the library in this folder instead of the current one, for this run only "
                      "(omabook libraries --use changes the one in use).",
                      "folder"});
    parser.addOption({"in",
                      "With add: the spot to add the path inside; with move: the spot to put it in. By its path, the end of it, or its id.",
                      "spot"});
    parser.addOption({"top", "With move: put the spot at the top, in no other."});
    parser.addPositionalArgument("verb", "What to do; nothing to list the spots.",
                                 "[add <path> | rename <spot> <name> | move <spot> --in <spot> | remove <spot>]");
}

// The verb the words ask for, when they are what it takes: move needs --in or --top.
[[nodiscard]] const Verb *verbOf(const QCommandLineParser &parser) {
    const QStringList words = parser.positionalArguments();
    const QString name = words.value(0);
    const auto *const verb = std::ranges::find_if(verbs, [&name](const Verb &candidate) { return candidate.name == name; });
    if (verb == verbs.end() || words.size() != (verb->words == 0 ? 0 : verb->words + 1))
        return nullptr;
    if (verb->name == "move"_L1 && parser.isSet("top") == !parser.value("in").isEmpty())
        return nullptr;
    return &*verb;
}

} // namespace

int runSpotsCli(const QStringList &arguments) {
    QCommandLineParser parser;
    describe(parser);
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = "omabook spots";
    parser.process(rest);
    const Verb *const verb = verbOf(parser);
    if (verb == nullptr) {
        CliOutput::print(stderr, parser.helpText().trimmed());
        return 1;
    }
    Library library(parser.isSet("library") ? parser.value("library") : Settings().libraryPath());
    library.onBringingUpToDate([](const QString &said) { CliOutput::print(stderr, said); });
    if (QString error; !library.open(&error))
        return CliOutput::fail(error);
    return verb->run({.library = &library, .parser = &parser, .words = parser.positionalArguments().mid(1), .json = parser.isSet("json")});
}
