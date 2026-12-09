#include "mcp.h"

// The tools that settle a scan's findings (#398): each names the command
// (scansettlecommands), which does the work and prints JSON.

namespace {

using namespace Mcp;
using namespace Qt::StringLiterals;

[[nodiscard]] QString numbered(const QJsonObject &arguments, QLatin1StringView name) {
    return QString::number(arguments.value(name).toInteger());
}

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered = [] {
    const QJsonObject scan = integer("The scan's number, as scans_list gives it.", 1);
    registerTool({"scan_findings", "List a scan's findings",
                  "The findings of a scan, each as scan_show has it, and whether the scan is \"open\" (a finding still waits). "
                  "With \"state\", only those that are \"added\" (each made a paper copy), \"waiting\" (for someone to say what "
                  "they are: scan_finding_correct, scan_finding_dismiss) or \"dismissed\" (nothing to add). With \"added_as\", "
                  "only the spines added \"read\" (as printed) or with a \"catalog\"'s details, for checking either kind.",
                  schema({{"scan", scan},
                          {"state", choice("Only the findings in this state.", {u"added"_s, u"waiting"_s, u"dismissed"_s})},
                          {"added_as", choice("Only the spines added this way.", {u"read"_s, u"catalog"_s})}},
                         {"scan"}),
                  ReadOnly, [](const QJsonObject &arguments) {
                      QStringList words{u"scan"_s, u"findings"_s, numbered(arguments, "scan"_L1)};
                      if (arguments.contains("state"_L1))
                          words << u"--state"_s << arguments.value("state"_L1).toString();
                      if (arguments.contains("added_as"_L1))
                          words << u"--added-as"_s << arguments.value("added_as"_L1).toString();
                      return command(words);
                  }});
    registerTool({"scan_finding_dismiss", "Dismiss findings of a scan",
                  "Says of findings that wait that they are nothing to add: each becomes \"dismissed\" and stays in its scan, and "
                  "nothing is added or removed. Only a finding that waits can be dismissed; when one of those named does not, "
                  "none is. Answers the \"findings\" as they are now. A scan in which nothing waits any more is no longer open.",
                  schema({{"findings", list("The findings' numbers, as scan_findings gives them.", integer("A finding's number.", 1))}},
                         {"findings"}),
                  Changes, [](const QJsonObject &arguments) {
                      QStringList words{u"scan"_s, u"dismiss"_s};
                      for (const auto &finding : arguments.value("findings").toArray())
                          words << QString::number(finding.toInteger());
                      return command(words);
                  }});
    registerTool(
        {"scan_finding_correct", "Say what a waiting finding is",
         "Corrects a finding that waits by what the user (or you, reading its piece of the photo) says it is: its "
         "\"isbn\", or its \"title\" with its \"authors\" when known. An ISBN is looked up as isbn_add looks one up. A "
         "title is the library's own book of that title when it has one (none of its details change); else every "
         "metadata plugin that is on is asked, and their answer is taken only when they know one book by it. A sure "
         "answer adds a paper copy, of the library's book or of a new book in no collection, and the \"finding\" "
         "answered is \"added\", with its \"copy\", \"book\" and \"title\", and \"new_book\" says whether the book was "
         "made for it. Otherwise nothing is added and the finding still waits, with \"why\": \"unknown\" (no catalog "
         "knows it), \"not_looked_up\" (none could be asked) or \"several\" (the catalogs know several books by that "
         "title: give the authors, or the ISBN). With \"as_typed\" no catalog is asked: a title the library has not "
         "becomes a new book with exactly the title and authors given, for a book no catalog knows. Only a finding "
         "that waits can be corrected.",
         schema({{"finding", integer("The finding's number, as scan_findings gives it.", 1)},
                 {"isbn", string("The ISBN as on the book: 10 or 13 digits, hyphens and spaces are fine.")},
                 {"title", string("The book's title. Give this or the ISBN, not both.")},
                 {"authors", list("The title's authors, to tell it from another book of that title.", string("An author's name."))},
                 {"as_typed", boolean("With a title: ask no catalog, and add a book the library has not exactly as given.")}},
                {"finding"}),
         Changes,
         [](const QJsonObject &arguments) {
             QStringList words{u"scan"_s, u"correct"_s, numbered(arguments, "finding"_L1)};
             for (const auto &[argument, option] : {std::pair{"isbn"_L1, u"--isbn"_s}, std::pair{"title"_L1, u"--title"_s}})
                 if (arguments.contains(argument))
                     words << option << arguments.value(argument).toString();
             for (const auto &author : arguments.value("authors"_L1).toArray())
                 words << u"--author"_s << author.toString();
             if (arguments.value("as_typed"_L1).toBool())
                 words << u"--as-typed"_s;
             return command(words);
         },
         true});
    registerTool({"scan_finding_answer", "Say whether a book's copy moved, or this is a second copy",
                  "Answers findings that wait as \"moved\": the book seen in a photo of a spot has no copy there, and its paper "
                  "\"copy\" stands elsewhere (at \"spot_path\"). Ask the user which it is. \"moved\": that copy stands in the "
                  "photo's spot from now on (it gains the ISBN read when it had none), and the finding becomes \"seen\". "
                  "\"second\": a new paper copy of the book is added, standing in the photo's spot with the ISBN read, and the "
                  "finding becomes \"added\"; the copy elsewhere stays where it is. Only a finding that waits as \"moved\" can be "
                  "answered; when one of those named does not, none is. Answers the \"findings\" as they are now.",
                  schema({{"findings", list("The findings' numbers, as scan_findings gives them.", integer("A finding's number.", 1))},
                          {"answer", choice("Whether the copy moved here, or this is a second copy.", {u"moved"_s, u"second"_s})}},
                         {"findings", "answer"}),
                  Changes, [](const QJsonObject &arguments) {
                      QStringList words{u"scan"_s, arguments.value("answer"_L1).toString() == "second"_L1 ? u"second"_s : u"moved"_s};
                      for (const auto &finding : arguments.value("findings").toArray())
                          words << QString::number(finding.toInteger());
                      return command(words);
                  }});
    registerTool({"scan_close", "Close a scan",
                  "Closes a scan: every finding of it that still waits is dismissed, so nothing of it waits any more. Nothing is "
                  "added or removed, and the scan is kept: scan_show still has its photos, its findings and the \"books\" that "
                  "came from it. Answers the scan as scan_show does. Ask the user before closing a scan with findings that wait: "
                  "each could still be corrected (scan_finding_correct).",
                  schema({{"scan", scan}}, {"scan"}), Changes,
                  [](const QJsonObject &arguments) { return command({u"scan"_s, u"close"_s, numbered(arguments, "scan"_L1)}); }});
    return true;
}();

} // namespace
