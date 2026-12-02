#include "mcp.h"

// The tools of a book looked up by its bare ISBN (#380): each names the
// command (isbncommands), which does the work and prints JSON.

namespace {

using namespace Mcp;
using namespace Qt::StringLiterals;

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered = [] {
    const QJsonObject isbn = string("The ISBN as on the book: 10 or 13 digits, hyphens and spaces are fine.");
    registerTool({"isbn_lookup", "Look a book up by its ISBN",
                  "Asks every metadata plugin that is on for a bare ISBN, and says what isbn_add would do with it; nothing is "
                  "changed. \"candidate\" is what the catalogs say of the book (they answer with the work, so its own \"isbn\" "
                  "may be another edition's; \"isbn\" beside it is the one asked for, as 13 digits). \"new_book\" says whether "
                  "the library has the book already: when it has, \"book\" is its number and \"matched_by\" how it was found, and "
                  "\"copy\" is the paper copy of it that has this ISBN already, when there is one. "
                  "What is no ISBN (a wrong check digit, not 10 or 13 digits) is refused, as is one no catalog knows.",
                  schema({{"isbn", isbn}}, {"isbn"}), ReadOnly,
                  [](const QJsonObject &arguments) { return command({u"isbn"_s, arguments.value("isbn").toString(), u"--dry-run"_s}); }});
    registerTool({"isbn_add", "Add a book on paper by its ISBN",
                  "Looks a bare ISBN up as isbn_lookup does and adds what was found as a book the user has on paper: another "
                  "paper copy of the book when the library has it already (as a file or on paper; none of its details change), "
                  "or else a new book in no collection, with the catalog's details and one paper copy. Answers the \"book\", "
                  "whether it is a \"new_book\", the \"copy\" that was made and the \"isbn\" asked for, which is the copy's: a "
                  "new book's own ISBN is left empty. The copy also takes the year and publisher the catalog gave, which are "
                  "the edition's. A book that already has a copy with this ISBN gains none and the tool fails saying so, "
                  "unless \"another\" is true: a second copy of the same edition. Call isbn_lookup first to show the user "
                  "what would be added.",
                  schema({{"isbn", isbn}, {"another", boolean("Add a copy also when the book already has one with this ISBN.")}}, {"isbn"}),
                  Changes, [](const QJsonObject &arguments) {
                      QStringList asked{u"isbn"_s, arguments.value("isbn").toString()};
                      if (arguments.value("another").toBool())
                          asked << u"--another"_s;
                      return command(asked);
                  }});
    return true;
}();

} // namespace
