#include "isbncommands.h"

#include <QCommandLineParser>
#include <QJsonObject>
#include <cstdio>
#include <memory>

#include "clioutput.h"
#include "graph.h"
#include "isbnlookup.h"
#include "library.h"
#include "settings.h"

using namespace Qt::StringLiterals;
using CliOutput::fail;
using CliOutput::print;
using CliOutput::printJson;

namespace {

// What was found, said in a line: the candidate, and what adding it would do.
[[nodiscard]] QString said(const IsbnLookup::Found &found) {
    const QString candidate =
        u"%1\t%2\t%3\t%4"_s.arg(found.isbn, found.candidate.source, found.candidate.meta.title, found.candidate.meta.authorText());
    if (found.copy > 0)
        return candidate + '\t'
               + u"book %1 already has a paper copy with this ISBN, copy %2 (--another adds one more)"_s.arg(found.mine.book)
                     .arg(found.copy);
    return candidate + '\t'
           + (found.mine.book > 0 ? u"would be a paper copy of book %1 (%2)"_s.arg(found.mine.book).arg(BookMatch::describe(found.mine.how))
                                  : u"would be a new book"_s);
}

} // namespace

int runIsbnCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription(
        "Look a book up by its bare ISBN with every metadata plugin that is on (see omabook plugins), and add it on paper: as "
        "another paper copy of the book when the library has it already, as a file or on paper, or else as a new book, in no "
        "collection, with one paper copy. The ISBN is the copy's own, with the year and publisher the catalog gives; a book "
        "that already has a copy with this ISBN gains none unless --another says so. The ISBN is 10 or 13 digits; hyphens "
        "and spaces are fine.");
    parser.addHelpOption();
    parser.addOption({"json", "Print the result as JSON."});
    parser.addOption({"library",
                      "Use the library in this folder instead of the current one, for this run only "
                      "(omabook libraries --use changes the one in use).",
                      "folder"});
    parser.addOption({"dry-run", "Show what was found and what adding it would do; add nothing."});
    parser.addOption({"another", "Add a copy also when the book already has one with this ISBN: a second copy of the same edition."});
    parser.addPositionalArgument("isbn", "The ISBN, as on the book.");
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = "omabook isbn";
    parser.process(rest);
    if (parser.positionalArguments().size() != 1) {
        print(stderr, parser.helpText().trimmed());
        return 1;
    }
    // What is no ISBN is refused before the library is opened or anyone is asked.
    const auto isbn = IsbnLookup::isbn13(parser.positionalArguments().constFirst());
    if (!isbn)
        return fail(isbn.error().text());
    const auto library = std::make_unique<Library>(parser.isSet("library") ? parser.value("library") : Settings().libraryPath());
    library->onBringingUpToDate([](const QString &words) { print(stderr, words); });
    QString error;
    if (!library->open(&error))
        return fail(error);
    const auto found = IsbnLookup::find(*library, *isbn);
    if (!found)
        return fail(found.error().text());
    for (const QString &problem : found->problems)
        print(stderr, problem);
    const bool json = parser.isSet("json");
    if (parser.isSet("dry-run")) {
        if (json)
            printJson(found->toJson());
        else
            print(stdout, said(*found));
        return 0;
    }
    const auto added = IsbnLookup::add(*library, *found, parser.isSet("another") ? IsbnLookup::Again::Yes : IsbnLookup::Again::No);
    if (!added)
        return fail(
            added.error().text()
            + (added.error().code() == Failure::Code::IsbnCopyThere ? u" For a second copy of this edition, add --another."_s : QString()));
    Graph(*library).bookNode(added->book); // how the book is held, as the graph says it
    if (json)
        printJson(added->toJson());
    else
        print(stdout, (added->newBook ? u"Added book %1 with paper copy %2: %3"_s : u"Added paper copy %2 of book %1: %3"_s)
                          .arg(added->book)
                          .arg(added->copy.id)
                          .arg(added->title));
    return 0;
}
