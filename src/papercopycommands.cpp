#include "papercopycommands.h"

#include <QCommandLineParser>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <limits>
#include <memory>
#include <optional>
#include <print>
#include <tuple>
#include <utility>

#include "copyops.h"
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

// What is asked: a book's copies listed, a copy of a book added, or a copy changed or removed.
struct Asked {
    enum class What : std::uint8_t { List, Add, Set, Remove };
    What what = What::List;
    qint64 number = 0;  // the book's, or to change or remove one the copy's
    CopyOps::Said said; // of the copy added or changed
};

// What sets a copy apart, each an option of `add` and `set`, with what the help says of it.
constexpr std::array details{std::pair{"isbn"_L1, "Its own ISBN, the edition's: 10 or 13 digits, hyphens and spaces are fine."_L1},
                             std::pair{"edition"_L1, R"(Which edition it is, as you would say it: "6th", "Folio Society".)"_L1},
                             std::pair{"year"_L1, "The year this edition is of; 0 for none."_L1},
                             std::pair{"publisher"_L1, "Who published this edition."_L1},
                             std::pair{"note"_L1, R"(A note of your own on this copy: "signed", "grandfather's".)"_L1},
                             std::pair{"spot"_L1, R"(Where it stands: a spot's path ("Study > Left cabinet > Shelf 2"), the )"
                                                  R"(end of one that ends no other ("Shelf 2"), or its id; empty for nowhere. )"
                                                  R"(omabook spots lists them and adds one.)"_L1}};

// What the options say of a copy: each one given, an empty one to take it away. Why not, when the year is none.
[[nodiscard]] std::expected<CopyOps::Said, QString> saidBy(const QCommandLineParser &parser) {
    const auto given = [&parser](QLatin1StringView name) { return parser.isSet(name) ? std::optional(parser.value(name)) : std::nullopt; };
    CopyOps::Said said{.isbn = given("isbn"_L1),
                       .edition = given("edition"_L1),
                       .publisher = given("publisher"_L1),
                       .note = given("note"_L1),
                       .year = {},
                       .spot = given("spot"_L1)};
    if (const auto year = given("year"_L1)) {
        const auto number = year->trimmed().isEmpty() ? std::optional<qint64>(0) : Numbers::whole(year->trimmed());
        if (!number || *number > std::numeric_limits<int>::max())
            return std::unexpected(Failure(Failure::Code::NotAYear, {*year}).text());
        said.year = static_cast<int>(*number);
    }
    return said;
}

// What the words after the command's name ask, with what the options say of a copy, or why they ask nothing.
[[nodiscard]] std::expected<Asked, QString> askedBy(const QStringList &words, const QCommandLineParser &parser) {
    static constexpr std::array verbs{std::tuple{"add"_L1, Asked::What::Add, "book"_L1}, std::tuple{"set"_L1, Asked::What::Set, "copy"_L1},
                                      std::tuple{"remove"_L1, Asked::What::Remove, "copy"_L1}};
    const auto *const verb = std::ranges::find_if(verbs, [&words](const auto &one) { return std::get<0>(one) == words.first(); });
    const bool named = verb != verbs.end();
    if (named != (words.size() == 2))
        return std::unexpected(named ? u"Say which: omabook copies %1 <%2>."_s.arg(words.first(), std::get<2>(*verb))
                                     : u"A book's copies are listed by its number: omabook copies <book>."_s);
    if (const auto why = Numbers::notNumbers({words.last()}))
        return std::unexpected(*why);
    const auto said = saidBy(parser);
    if (!said)
        return std::unexpected(said.error());
    const bool takesDetails = named && std::get<1>(*verb) != Asked::What::Remove;
    if (!takesDetails && *said != CopyOps::Said{})
        return std::unexpected(u"What sets a copy apart is said with add or set: omabook copies set <copy> --note signed."_s);
    return Asked{.what = named ? std::get<1>(*verb) : Asked::What::List, .number = words.last().toLongLong(), .said = *said};
}

// A copy in a line: its number, what it is called, when it was added, what else is known of it, and where it stands.
[[nodiscard]] QString lineOf(const QJsonObject &copy) {
    QStringList known;
    if (const QString isbn = copy.value("isbn"_L1).toString(); !isbn.isEmpty())
        known << u"ISBN "_s + isbn;
    for (const QLatin1StringView field : {"edition"_L1, "publisher"_L1, "note"_L1})
        if (const QString said = copy.value(field).toString(); !said.isEmpty() && said != copy.value("name"_L1).toString())
            known << said;
    if (const int year = copy.value("year"_L1).toInt(); year > 0)
        known << QString::number(year);
    if (const QString spot = copy.value("spot_path"_L1).toString(); !spot.isEmpty())
        known << u"in "_s + spot;
    const QString day = QDateTime::fromSecsSinceEpoch(copy.value("added"_L1).toInteger()).date().toString(Qt::ISODate);
    return u"%1\t%2\tadded %3\t%4"_s.arg(copy.value("id"_L1).toInteger()).arg(copy.value("name"_L1).toString(), day, known.join(", "_L1));
}

int list(const Library &library, qint64 book, bool json) {
    if (!library.book(book))
        return failLine(Failure(Failure::Code::NoSuchBook, {QString::number(book)}).text());
    const QJsonArray copies = CopyOps::of(library, book);
    if (json)
        printJson({{"book", book}, {"copies", copies}});
    else
        for (const QJsonValue copy : copies)
            printLine(stdout, lineOf(copy.toObject()).trimmed());
    return 0;
}

// Says what became of a copy, or why nothing did.
int said(const Library &library, const std::expected<PaperCopy, Failure> &copy, const QString &words, bool json) {
    if (!copy)
        return failLine(whyNot(copy.error()));
    const QJsonObject described = CopyOps::described(library, *copy);
    if (json)
        printJson(described);
    else
        printLine(stdout, words.arg(copy->id).arg(copy->book).arg(described.value("name"_L1).toString()));
    return 0;
}

} // namespace

int runCopiesCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription("List a book's paper copies, the physical books you have of it, add one, say what sets one apart, "
                                     "or remove one. A copy can carry its own ISBN, edition, year, publisher and a note, and stand in "
                                     "a spot (omabook spots). It is called by the first it has of its edition, its note and the "
                                     "name of its spot, else \"Copy 2\" by the order they were added. "
                                     "With set, only what you name changes, and an option given empty takes that away. A book is paper "
                                     "for as long as it has a copy; with its last copy removed it stays in the library, on the wishlist "
                                     "when it has no file either.");
    parser.addHelpOption();
    parser.addOption({"json", "Print the result as JSON."});
    parser.addOption({"library",
                      "Use the library in this folder instead of the current one, for this run only "
                      "(omabook libraries --use changes the one in use).",
                      "folder"});
    parser.addOption({"lent", "With remove: remove the copy also when it is lent out. Its loan is kept, open until it is ended."});
    for (const auto &[name, help] : details)
        parser.addOption({QString(name), QString(help), name == "year"_L1 || name == "spot"_L1 ? QString(name) : u"text"_s});
    parser.addPositionalArgument("book", "The book's number, to list its copies.", "<book> | add <book> | set <copy> | remove <copy>");
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = "omabook copies";
    parser.process(rest);
    const QStringList words = parser.positionalArguments();
    if (words.isEmpty() || words.size() > 2) {
        printLine(stderr, parser.helpText().trimmed());
        return 1;
    }
    const auto asked = askedBy(words, parser);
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
        return said(**library, CopyOps::add(**library, asked->number, asked->said), u"Added paper copy %1 of book %2: %3."_s, json);
    case Set:
        return said(**library, CopyOps::change(**library, asked->number, asked->said), u"Paper copy %1 of book %2 is now: %3."_s, json);
    case Remove:
        // One that is lent out only when told to: its loan stays, open until it is ended (Loans).
        return said(**library,
                    CopyOps::remove(**library, asked->number, parser.isSet("lent") ? Loans::Lent::RemoveAnyway : Loans::Lent::Refuse),
                    u"Removed paper copy %1 of book %2: %3."_s, json);
    }
    return 1;
}
