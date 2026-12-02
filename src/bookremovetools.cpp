#include "mcp.h"

// The tool that removes a book (#404): it names the command
// (bookremovecommands), which goes through BookRemoval as the window does,
// so a book with a paper copy lent out is refused the same way everywhere.

namespace {

using namespace Mcp;
using namespace Qt::StringLiterals;

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered = [] {
    registerTool({"book_remove", "Remove a book",
                  "Takes a book out of the library and moves its folder (every format and the cover) to the trash. A book "
                  "with a paper copy lent out is refused, with who has it: only when the user says so, remove it with lent "
                  "true; its loans are kept. Ask the user first.",
                  schema({{"id", integer("The book's number.", 1)},
                          {"lent", boolean("Remove the book also when a paper copy of it is lent out; its loans are kept, open "
                                           "until they are ended.")}},
                         {"id"}),
                  Destructive, [](const QJsonObject &arguments) {
                      QStringList words{u"remove"_s, QString::number(arguments.value("id"_L1).toInteger())};
                      if (arguments.value("lent"_L1).toBool())
                          words << u"--lent"_s;
                      return command(words);
                  }});
    return true;
}();

} // namespace
