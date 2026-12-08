#include "mcp.h"

// The tools of a book's paper copies (#393), of what each carries (#395) and where it stands (#396):
// each names the command (papercopycommands), which does the work and prints JSON.

namespace {

using namespace Mcp;
using namespace Qt::StringLiterals;

[[nodiscard]] QString numbered(const QJsonObject &arguments, QLatin1StringView name) {
    return QString::number(arguments.value(name).toInteger());
}

// What a tool says of a copy, as the command's options: each one named, an empty one too.
[[nodiscard]] QStringList details(const QJsonObject &arguments) {
    QStringList options;
    for (const QLatin1StringView name : {"isbn"_L1, "edition"_L1, "publisher"_L1, "note"_L1, "spot"_L1})
        if (arguments.contains(name))
            options << u"--%1=%2"_s.arg(name, arguments.value(name).toString());
    if (arguments.contains("year"_L1))
        options << u"--year=%1"_s.arg(arguments.value("year"_L1).toInteger());
    return options;
}

// A tool's schema with what sets a copy apart beside what it had, none of it required.
[[nodiscard]] QJsonObject withDetails(QJsonObject made) {
    QJsonObject properties = made.value("properties"_L1).toObject();
    properties.insert("isbn"_L1,
                      string("This copy's own ISBN, the edition's: 10 or 13 digits, hyphens and spaces are fine; kept as 13 digits."));
    properties.insert("edition"_L1, string(R"(Which edition it is, as the user would say it: "6th", "Folio Society".)"));
    properties.insert("year"_L1, integer("The year this edition is of; 0 for none."));
    properties.insert("publisher"_L1, string("Who published this edition."));
    properties.insert("note"_L1, string(R"(The user's own note on this copy: "signed", "grandfather's".)"));
    properties.insert("spot"_L1, string("Where it stands: a spot's id or path as spots_list gives it, or the end of a path that ends "
                                        "no other (\"Shelf 2\"); empty for nowhere. spot_add adds one."));
    made.insert("properties"_L1, properties);
    return made;
}

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered = [] {
    registerTool({"copies_list", "List a book's paper copies",
                  "The paper copies of a book: the physical books the user has of it, each with its number, when it was added, "
                  "what sets it apart (\"isbn\", \"edition\", \"year\", \"publisher\", \"note\"; empty or 0 where nothing was "
                  "said), where it stands (\"spot\", its spot's id, and \"spot_path\", as \"Study › Left cabinet › Shelf "
                  "2\"; empty for nowhere said) and its \"name\": what to call it, which is its edition, else its note, else "
                  "the name of its spot, else \"Copy 2\" by the order the copies were added. A book has any number of them beside any number of files, and is paper (\"held\" is "
                  "\"paper\" or \"both\", is:paper finds it) for as long as it has one.",
                  schema({{"book", integer("The book's number.", 1)}}, {"book"}), ReadOnly,
                  [](const QJsonObject &arguments) { return command({u"copies"_s, numbered(arguments, "book"_L1)}); }});
    registerTool({"copy_add", "Add a paper copy of a book",
                  "Records another physical copy the user has of a book in the library, with whatever sets it apart, and answers "
                  "it as copies_list lists it. The ISBN, edition, year and publisher are this copy's own: the book's details "
                  "do not change. For a book that is not in the library yet, use book_add_entry, or isbn_add with its ISBN.",
                  withDetails(schema({{"book", integer("The book's number.", 1)}}, {"book"})), Changes, [](const QJsonObject &arguments) {
                      return command(QStringList{u"copies"_s, u"add"_s, numbered(arguments, "book"_L1)} + details(arguments));
                  }});
    registerTool({"copy_set", "Say what sets a paper copy apart",
                  "Changes a paper copy's own ISBN, edition, year, publisher or note, or where it stands, by the number "
                  "copies_list gives it. Only "
                  "what is given changes; an empty text, or a year of 0, takes that away. Answers the copy as it is now, with "
                  "its \"name\". What is no ISBN is refused, and so is a spot that is none or that names more than one.",
                  withDetails(schema({{"copy", integer("The copy's number.", 1)}}, {"copy"})), Changes, [](const QJsonObject &arguments) {
                      return command(QStringList{u"copies"_s, u"set"_s, numbered(arguments, "copy"_L1)} + details(arguments));
                  }});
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
