#include "spotcommands.h"

#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonObject>
#include <cstdio>
#include <expected>

#include "clioutput.h"
#include "library.h"
#include "settings.h"
#include "spots.h"

using namespace Qt::StringLiterals;

namespace {

// A spot as the command and the tools say it: what it is, and its "path".
[[nodiscard]] QJsonObject described(const SpotTree &tree, const Spot &spot) {
    QJsonObject object = spot.toJson();
    object.insert("path"_L1, tree.pathText(spot.id));
    return object;
}

int list(const Library &library, bool json) {
    const SpotTree tree(library);
    QJsonArray spots;
    for (const Spot &spot : tree.all()) {
        if (json)
            spots << described(tree, spot);
        else
            CliOutput::print(stdout, tree.pathText(spot.id) + u'\t' + spot.id);
    }
    if (json)
        CliOutput::printJson(QJsonObject{{"spots", spots}});
    return 0;
}

int add(const Library &library, const QString &path, const QString &in, bool json) {
    QString parent;
    if (!in.isEmpty()) {
        const auto found = SpotTree(library).find(in);
        if (!found)
            return CliOutput::refuse(found.error(), json, u"See omabook spots."_s);
        parent = found->id;
    }
    const auto added = Spots::add(library, path, parent);
    if (!added)
        return CliOutput::refuse(added.error(), json);
    const SpotTree tree(library);
    if (json)
        CliOutput::printJson(described(tree, *added));
    else
        CliOutput::print(stdout, u"Added the spot %1."_s.arg(tree.pathText(added->id)));
    return 0;
}

void describe(QCommandLineParser &parser) {
    parser.setApplicationDescription(
        "List the spots your paper copies stand in, by their paths (Study > Left cabinet > Shelf 2), or add one. Spots are a tree "
        "of your own, of any depth and with any names: a room, a cabinet in it, a row in that, a box in the attic. A copy stands "
        "in one spot or in none: omabook copies set <copy> --spot \"Shelf 2\" puts it there.\n\n"
        "  add <path>    add a spot, and each spot above it in the path that is not there yet: add \"Study > Left cabinet\"\n"
        "                adds Study too where there is none (--in puts the path inside another spot)\n\n"
        "Spots stay on your own computers: they are in no collection you share or publish.");
    parser.addHelpOption();
    parser.addOption({"json", R"(Print the result as JSON; a refusal as {"error": why, "code": its code}.)"});
    parser.addOption({"library",
                      "Use the library in this folder instead of the current one, for this run only "
                      "(omabook libraries --use changes the one in use).",
                      "folder"});
    parser.addOption({"in", "With add: the spot to add the path inside, by its path, the end of it, or its id.", "spot"});
    parser.addPositionalArgument("verb", "What to do; nothing to list the spots.", "[add <path>]");
}

} // namespace

int runSpotsCli(const QStringList &arguments) {
    QCommandLineParser parser;
    describe(parser);
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = "omabook spots";
    parser.process(rest);
    const QStringList words = parser.positionalArguments();
    const bool adding = words.value(0) == "add"_L1;
    if (adding ? words.size() != 2 : !words.isEmpty()) {
        CliOutput::print(stderr, parser.helpText().trimmed());
        return 1;
    }
    Library library(parser.isSet("library") ? parser.value("library") : Settings().libraryPath());
    library.onBringingUpToDate([](const QString &said) { CliOutput::print(stderr, said); });
    if (QString error; !library.open(&error))
        return CliOutput::fail(error);
    const bool json = parser.isSet("json");
    return adding ? add(library, words.last(), parser.value("in"), json) : list(library, json);
}
