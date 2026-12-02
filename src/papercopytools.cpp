#include "mcp.h"

// The tools of a book's paper copies (#393): each names the command
// (papercopycommands), which does the work and prints JSON.

namespace {

using namespace Mcp;
using namespace Qt::StringLiterals;

[[nodiscard]] QString numbered(const QJsonObject &arguments, QLatin1StringView name) {
    return QString::number(arguments.value(name).toInteger());
}

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered = [] {
    registerTool({"copies_list", "List a book's paper copies",
                  "The paper copies of a book: the physical books the user has of it, each with its number and when it was "
                  "added. A book has any number of them beside any number of files, and is paper (\"held\" is \"paper\" or "
                  "\"both\", is:paper finds it) for as long as it has one.",
                  schema({{"book", integer("The book's number.", 1)}}, {"book"}), ReadOnly,
                  [](const QJsonObject &arguments) { return command({u"copies"_s, numbered(arguments, "book"_L1)}); }});
    registerTool({"copy_add", "Add a paper copy of a book",
                  "Records another physical copy the user has of a book in the library, and answers it with its number. For a "
                  "book that is not in the library yet, use book_add_entry.",
                  schema({{"book", integer("The book's number.", 1)}}, {"book"}), Changes,
                  [](const QJsonObject &arguments) { return command({u"copies"_s, u"add"_s, numbered(arguments, "book"_L1)}); }});
    registerTool({"copy_remove", "Remove a paper copy",
                  "Removes one paper copy, by the number copies_list gives it; a copy's number is never given to another. The "
                  "book stays in the library also when this was its last copy: with no file either it is then on the wishlist. "
                  "A copy that is lent out is refused, with who has it: only when the user says so, remove it with lent true; "
                  "its loan is kept. Ask the user before removing.",
                  schema({{"copy", integer("The copy's number.", 1)},
                          {"lent", boolean("Remove the copy also when it is lent out; its loan is kept, open until it is ended.")}},
                         {"copy"}),
                  Destructive, [](const QJsonObject &arguments) {
                      QStringList words{u"copies"_s, u"remove"_s, numbered(arguments, "copy"_L1)};
                      if (arguments.value("lent"_L1).toBool())
                          words << u"--lent"_s;
                      return command(words);
                  }});
    return true;
}();

} // namespace
