#include "papercopycommands.h"

#include <QCommandLineParser>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <memory>
#include <print>
#include <tuple>

#include "graph.h"
#include "library.h"
#include "loans.h"
#include "numberoptions.h"
#include "papercopies.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

void printLine(FILE *stream, const QString &text) {
    std::println(stream, "{}", qPrintable(text));
    std::ignore = fflush(stream); // Nothing better to do when the terminal is gone.
}

int failLine(const QString &why) {
    printLine(stderr, why);
    return 1;
}

void printJson(const QJsonObject &object) {
    printLine(stdout, QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Indented)).trimmed());
}

// Why a copy wasn't removed, and for one that is lent out how to remove it all the same.
[[nodiscard]] QString whyNot(const Failure &failure) {
    return failure.code() == Failure::Code::CopyLentOut ? failure.text() + u" To remove it all the same, add --lent."_s : failure.text();
}

[[nodiscard]] std::expected<std::unique_ptr<Library>, QString> openLibrary(const QCommandLineParser &parser) {
    auto library = std::make_unique<Library>(parser.isSet("library") ? parser.value("library") : Settings().libraryPath());
    library->onBringingUpToDate([](const QString &said) { printLine(stderr, said); });
    QString error;
    if (!library->open(&error))
        return std::unexpected(error);
    return library;
}

[[nodiscard]] QString dayOf(const PaperCopy &copy) { return QDateTime::fromSecsSinceEpoch(copy.added).date().toString(Qt::ISODate); }

// What is asked: a book's copies listed, a copy of a book added, or a copy removed.
struct Asked {
    enum class What : std::uint8_t { List, Add, Remove };
    What what = What::List;
    qint64 number = 0; // the book's, or to remove one the copy's
};

// What the words after the command's name ask, or why they ask nothing.
[[nodiscard]] std::expected<Asked, QString> askedBy(const QStringList &words) {
    const bool adds = words.first() == "add"_L1;
    const bool removes = words.first() == "remove"_L1;
    if ((adds || removes) != (words.size() == 2))
        return std::unexpected(adds || removes ? u"Say which: omabook copies %1 <%2>."_s.arg(words.first(), adds ? "book" : "copy")
                                               : u"A book's copies are listed by its number: omabook copies <book>."_s);
    if (const auto why = Numbers::notNumbers({words.last()}))
        return std::unexpected(*why);
    if (adds || removes)
        return Asked{.what = adds ? Asked::What::Add : Asked::What::Remove, .number = words.last().toLongLong()};
    return Asked{.what = Asked::What::List, .number = words.last().toLongLong()};
}

int list(const Library &library, qint64 book, bool json) {
    if (!library.book(book))
        return failLine(Failure(Failure::Code::NoSuchBook, {QString::number(book)}).text());
    QJsonArray copies;
    for (const PaperCopy &copy : PaperCopies::of(library, book)) {
        copies << copy.toJson();
        if (!json)
            printLine(stdout, u"%1\tadded %2"_s.arg(copy.id).arg(dayOf(copy)));
    }
    if (json)
        printJson({{"book", book}, {"copies", copies}});
    return 0;
}

// Says what became of a copy, or why nothing did.
int said(const Library &library, const std::expected<PaperCopy, Failure> &copy, const QString &words, bool json) {
    if (!copy)
        return failLine(whyNot(copy.error()));
    Graph(library).bookNode(copy->book); // how the book is held, as the graph says it
    if (json)
        printJson(copy->toJson());
    else
        printLine(stdout, words.arg(copy->id).arg(copy->book));
    return 0;
}

} // namespace

int runCopiesCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription("List a book's paper copies, the physical books you have of it, add one, or remove one. A book is "
                                     "paper for as long as it has a copy; with its last copy removed it stays in the library, on the "
                                     "wishlist when it has no file either.");
    parser.addHelpOption();
    parser.addOption({"json", "Print the result as JSON."});
    parser.addOption({"library",
                      "Use the library in this folder instead of the current one, for this run only "
                      "(omabook libraries --use changes the one in use).",
                      "folder"});
    parser.addOption({"lent", "With remove: remove the copy also when it is lent out. Its loan is kept, open until it is ended."});
    parser.addPositionalArgument("book", "The book's number, to list its copies.", "<book> | add <book> | remove <copy>");
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = "omabook copies";
    parser.process(rest);
    const QStringList words = parser.positionalArguments();
    if (words.isEmpty() || words.size() > 2) {
        printLine(stderr, parser.helpText().trimmed());
        return 1;
    }
    const auto asked = askedBy(words);
    if (!asked)
        return failLine(asked.error());
    const auto library = openLibrary(parser);
    if (!library)
        return failLine(library.error());
    const bool json = parser.isSet("json");
    switch (asked->what) {
        using enum Asked::What;
    case List:
        return list(**library, asked->number, json);
    case Add:
        return said(**library, PaperCopies::add(**library, asked->number), u"Added paper copy %1 of book %2."_s, json);
    case Remove:
        // One that is lent out only when told to: its loan stays, open until it is ended (Loans).
        return said(**library,
                    Loans::removeCopy(**library, asked->number, parser.isSet("lent") ? Loans::Lent::RemoveAnyway : Loans::Lent::Refuse),
                    u"Removed paper copy %1 of book %2."_s, json);
    }
    return 1;
}
