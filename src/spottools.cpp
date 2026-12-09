#include "mcp.h"

// The tools of the spots paper copies stand in (#396), and of renaming, moving
// and removing one (#397): each names the command (spotcommands), which does
// the work and prints JSON. A refusal comes back as the command words it,
// failing the tool. A copy is put in a spot by copy_add and copy_set
// (papercopytools), and found by one with books_search's spot:.

namespace {

using namespace Mcp;
using namespace Qt::StringLiterals;

// `omabook spots <words>`: what it answered, or, when it refused ({"error", "code"} with --json), why.
[[nodiscard]] Result spots(const QStringList &words) {
    const Result ran = command(QStringList{u"spots"_s} + words);
    return ran.failed() ? ran : Result::of(ran.data);
}

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered = [] {
    registerTool({"spots_list", "List the spots paper copies stand in",
                  "The spots the user's paper copies stand in: a tree of their own, of any depth and with any names (a room, "
                  "a cabinet in it, a row in that, a box in the attic). Each spot with its \"id\", \"name\", the id of the "
                  "spot it is in (\"parent\", empty at the top) and its \"path\" from the top, as \"Study › Left cabinet › "
                  "Shelf 2\". copies_list says where each copy of a book stands, and books_search with spot:Study finds the "
                  "books with a copy in Study or in any spot inside it.",
                  schema(), ReadOnly, [](const QJsonObject &) { return spots({}); }});
    registerTool({"spot_add", "Add a spot paper copies stand in",
                  "Adds a spot to the user's tree of spots, and answers it with its \"id\" and \"path\". Its \"name\" may be a path: the "
                  "names from the top down, with › or > between them (\"Study > Left cabinet > Shelf 2\"): each spot in it "
                  "that is not there yet is added too. With \"in\", the path is put inside that spot. Refused when every "
                  "spot it names is there already. Put a copy in a spot with copy_set and its \"spot\".",
                  schema({{"name", string("The spot's name, or the names from the top down to it, with > between them.")},
                          {"in", string("The spot to put it inside, by its id, its path, or the end of its path; none for the top.")}},
                         {"name"}),
                  Changes, [](const QJsonObject &arguments) {
                      QStringList words{u"add"_s, arguments.value("name"_L1).toString()};
                      if (const QString in = arguments.value("in"_L1).toString(); !in.isEmpty())
                          words << u"--in"_s << in;
                      return spots(words);
                  }});
    registerTool({"spot_rename", "Rename a spot paper copies stand in",
                  "Gives a spot another name; the path of every spot and copy in it follows. Answers the spot with its \"id\" "
                  "and \"path\". Refused when another spot in the same one has that name, and for a name with › or > in it.",
                  schema({{"spot", string("The spot, by its id, its path, or the end of its path.")},
                          {"name", string("Its new name: one name, not a path.")}},
                         {"spot", "name"}),
                  Changes, [](const QJsonObject &arguments) {
                      return spots({u"rename"_s, arguments.value("spot"_L1).toString(), arguments.value("name"_L1).toString()});
                  }});
    registerTool({"spot_move", "Move a spot, with all in it, into another",
                  "Puts a spot inside another spot, or at the top without \"in\", with every spot and copy in it. Answers the "
                  "spot with its new \"path\". Refused when \"in\" is the spot itself or a spot inside it, and when a spot of "
                  "its name is there already.",
                  schema({{"spot", string("The spot to move, by its id, its path, or the end of its path.")},
                          {"in", string("The spot to put it in, likewise; none or empty for the top.")}},
                         {"spot"}),
                  Changes, [](const QJsonObject &arguments) {
                      const QString in = arguments.value("in"_L1).toString();
                      return spots(QStringList{u"move"_s, arguments.value("spot"_L1).toString()}
                                   + (in.isEmpty() ? QStringList{u"--top"_s} : QStringList{u"--in"_s, in}));
                  }});
    registerTool({"spot_remove", "Remove a spot, keeping what stands in it",
                  "Removes a spot. The copies and spots in it go to the spot above it (\"into\", \"into_path\"), or, from a "
                  "spot at the top, the copies to no spot and the spots to the top. No copy is removed. Answers the spot "
                  "removed with its \"path\", and how many \"copies\" and \"spots\" were moved.",
                  schema({{"spot", string("The spot, by its id, its path, or the end of its path.")}}, {"spot"}), Changes,
                  [](const QJsonObject &arguments) { return spots({u"remove"_s, arguments.value("spot"_L1).toString()}); }});
    return true;
}();

} // namespace
