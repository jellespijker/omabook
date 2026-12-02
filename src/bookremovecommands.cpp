#include "bookremovecommands.h"

#include <QCommandLineParser>
#include <QJsonObject>
#include <cstdio>

#include "bookremoval.h"
#include "clioutput.h"
#include "library.h"
#include "numberoptions.h"
#include "settings.h"

using namespace Qt::StringLiterals;

int runRemoveCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription("Move a book's folder to the trash and take it out of the library.");
    parser.addHelpOption();
    parser.addOption({"json", "Print the result as JSON."});
    parser.addOption({"lent", "Remove the book also when a paper copy of it is lent out. Its loans are kept, open until they are ended."});
    parser.addOption({"library",
                      "Use the library in this folder instead of the current one, for this run only (omabook "
                      "libraries --use changes the one in use; add --create to start a new one there).",
                      "folder"});
    parser.addPositionalArgument("id", "The book's number.");
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = "omabook remove";
    parser.process(rest);
    if (parser.positionalArguments().size() != 1) {
        CliOutput::print(stderr, parser.helpText().trimmed());
        return 1;
    }
    if (const auto why = Numbers::problem(parser, {Numbers::book()}))
        return CliOutput::fail(*why);
    const qint64 book = parser.positionalArguments().first().toLongLong();
    Library library(parser.isSet("library") ? parser.value("library") : Settings().libraryPath());
    library.onBringingUpToDate([](const QString &said) { CliOutput::print(stderr, said); });
    if (QString error; !library.open(&error))
        return CliOutput::fail(error);
    const QString title = library.book(book).transform([](const Book &held) { return held.meta.title; }).value_or(QString());
    // One with a copy lent out only when told to: its loans stay, open until they are ended (BookRemoval).
    if (const auto removed = BookRemoval::remove(library, book, parser.isSet("lent") ? Loans::Lent::RemoveAnyway : Loans::Lent::Refuse);
        !removed)
        return CliOutput::fail(removed.error().code() == Failure::Code::BookLentOut
                                   ? removed.error().text() + u" To remove it all the same, add --lent."_s
                                   : removed.error().text());
    if (parser.isSet("json"))
        CliOutput::printJson(QJsonObject{{"removed", book}, {"title", title}});
    return 0;
}
