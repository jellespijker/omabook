#include "loancommands.h"

#include <QCommandLineParser>
#include <QDate>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <algorithm>
#include <array>
#include <cstdio>
#include <expected>
#include <functional>
#include <optional>
#include <utility>

#include "clioutput.h"
#include "library.h"
#include "loanops.h"
#include "loans.h"
#include "numberoptions.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

// The day an option names, today when it isn't given; why not, when what is given is no day.
[[nodiscard]] std::expected<QDate, QString> dayOf(const QCommandLineParser &parser, const QString &option) {
    if (!parser.isSet(option))
        return QDate::currentDate(); // the one place a loan's day is read from the clock: where a person says "today"
    if (!Numbers::day(parser.value(option)))
        return std::unexpected(u"--%1 takes a day written as 2026-03-10, not %2."_s.arg(option, parser.value(option)));
    return QDate::fromString(parser.value(option), Qt::ISODate);
}

// What a correction says of a day: nothing when the option isn't given, no day for "none" where that is allowed, else the day.
[[nodiscard]] std::expected<std::optional<QDate>, QString> correctedDay(const QCommandLineParser &parser, const QString &option,
                                                                        bool none) {
    if (!parser.isSet(option))
        return std::nullopt;
    if (none && parser.value(option) == "none"_L1)
        return QDate();
    return dayOf(parser, option).transform([](QDate day) { return std::optional(day); });
}

[[nodiscard]] QString said(QDate day) { return day.toString(Qt::ISODate); }

// A loan on a line: what it is called for short, the book and the copy, who has it and since when, and how it stands.
[[nodiscard]] QString line(const Library &library, const Loan &loan, QDate day) {
    const auto book = library.book(loan.book);
    QStringList words{loan.id.mid(2, 8), book ? book->meta.title : u"(a book not in this library)"_s,
                      loan.copyHere ? u"copy %1"_s.arg(loan.copy) : u"a copy since removed"_s, loan.borrower, u"lent "_s + said(loan.lent)};
    if (loan.due.isValid())
        words << (loan.overdue(day) ? u"overdue, due "_s : u"due "_s) + said(loan.due);
    if (loan.end == Loan::End::Returned)
        words << u"returned "_s + said(loan.ended);
    if (loan.end == Loan::End::WrittenOff)
        words << u"not returned, written off "_s + said(loan.ended);
    if (!loan.note.isEmpty())
        words << loan.note;
    return words.join(u'\t');
}

// What a command is asked: the words after its verb, and whether in JSON.
struct Asked {
    const QCommandLineParser *parser = nullptr; // the command's, which outlives this
    QStringList words;
    bool json = false;
};

int list(const Library &library, const Asked &asked) {
    const auto day = dayOf(*asked.parser, u"as-of"_s);
    if (!day)
        return CliOutput::fail(day.error());
    if (const auto why = Numbers::problem(*asked.parser, {{.name = u"book"_s, .least = 1}}))
        return CliOutput::fail(*why);
    const QList<Loan> shown = LoanOps::listed(
        library,
        {.ended = asked.parser->isSet("all"), .book = asked.parser->value("book").toLongLong(), .borrower = asked.parser->value("borrower")});
    if (!asked.json) {
        for (const Loan &loan : shown)
            CliOutput::print(stdout, line(library, loan, *day));
        return 0;
    }
    QJsonArray loans;
    QJsonArray books;
    QSet<qint64> listed;
    for (const Loan &loan : shown) {
        listed.insert(loan.book);
        QJsonObject one = loan.toJson(*day);
        const auto book = library.book(loan.book);
        one.insert("title", book ? book->meta.title : QString());
        loans << one;
    }
    // How much of each book listed is out, as the shelf says it.
    const QHash<qint64, LoanSummary> summaries = Loans::summaries(library, *day);
    QList<qint64> lent = summaries.keys();
    lent.removeIf([&listed](qint64 book) { return !listed.contains(book); });
    std::ranges::sort(lent);
    for (const qint64 book : std::as_const(lent)) {
        QJsonObject one = summaries.value(book).toJson();
        one.insert("book", book);
        books << one;
    }
    CliOutput::printJson(QJsonObject{{"as_of", said(*day)}, {"loans", loans}, {"books", books}});
    return 0;
}

int borrowers(const Library &library, const Asked &asked) {
    const QStringList names = LoanOps::borrowers(library);
    if (asked.json)
        CliOutput::printJson(QJsonObject{{"borrowers", QJsonArray::fromStringList(names)}});
    else
        for (const QString &name : names)
            CliOutput::print(stdout, name);
    return 0;
}

// Where the loans are listed, for a loan that is none: said here, where that is a command, and not in the window (#411).
[[nodiscard]] QString hintFor(const Failure &failure) {
    return failure.code() == Failure::Code::NoSuchLoan ? u"See omabook loans --all."_s : QString();
}

// What a change did to a loan, as it is now on `day`, or why it did nothing: `hint` says how to put that right.
int answer(const std::expected<Loan, Failure> &loan, const Asked &asked, QDate day, const std::function<QString(const Loan &)> &done,
           const QString &hint = {}) {
    if (!loan)
        return CliOutput::refuse(loan.error(), asked.json, hint.isEmpty() ? hintFor(loan.error()) : hint);
    if (asked.json)
        CliOutput::printJson(loan->toJson(day));
    else
        CliOutput::print(stdout, done(*loan));
    return 0;
}

int lend(const Library &library, const Asked &asked) {
    // `lend <copy> <borrower>`, or `lend <borrower> --book <book>`.
    const bool byBook = asked.parser->isSet("book");
    if (asked.words.size() != (byBook ? 1 : 2))
        return CliOutput::fail(u"Say which copy, or which book with --book: omabook loans lend <copy> <borrower>."_s);
    const auto notNumber =
        byBook ? Numbers::problem(*asked.parser, {{.name = u"book"_s, .least = 1}}) : Numbers::notNumbers({asked.words.first()});
    if (notNumber)
        return CliOutput::fail(*notNumber);
    const auto on = dayOf(*asked.parser, u"on"_s);
    if (!on)
        return CliOutput::fail(on.error());
    const std::expected<QDate, QString> due = asked.parser->isSet("due") ? dayOf(*asked.parser, u"due"_s) : QDate();
    if (!due)
        return CliOutput::fail(due.error());
    const auto loan = LoanOps::lend(library, {.book = asked.parser->value("book").toLongLong(),
                                              .loan = {.copy = byBook ? 0 : asked.words.first().toLongLong(),
                                                       .borrower = asked.words.last(),
                                                       .lent = *on,
                                                       .note = asked.parser->value("note"),
                                                       .due = *due}});
    const bool which = !loan && loan.error().code() == Failure::Code::WhichCopyToLend;
    return answer(
        loan, asked, *on,
        [](const Loan &lent) {
            return u"Lent paper copy %1 to %2 on %3: loan %4."_s.arg(lent.copy).arg(lent.borrower, said(lent.lent), lent.id);
        },
        which ? u"Lend one by its number: omabook loans lend <copy> <borrower>."_s : QString());
}

int takeBack(const Library &library, const Asked &asked) {
    const auto on = dayOf(*asked.parser, u"on"_s);
    if (!on)
        return CliOutput::fail(on.error());
    return answer(LoanOps::takeBack(library, asked.words.first(), *on), asked, *on, [](const Loan &loan) {
        return u"Paper copy %1 is back from %2 since %3: loan %4."_s.arg(loan.copy).arg(loan.borrower, said(loan.ended), loan.id);
    });
}

// What a write-off did to the book, as the JSON says it.
[[nodiscard]] QString afterName(LoanOps::AfterWriteOff after) {
    switch (after) {
        using enum LoanOps::AfterWriteOff;
    case LoanOnly:
        return u"copy_removed_before"_s;
    case KeepsCopies:
        return u"keeps_copies"_s;
    case KeepsFile:
        return u"keeps_file"_s;
    case Wishlist:
        return u"wishlist"_s;
    }
    std::unreachable();
}

// The same, said to a person: the copy's half, then the book's.
[[nodiscard]] QString told(const LoanOps::WrittenOff &written) {
    using enum LoanOps::AfterWriteOff;
    const Loan &loan = written.loan;
    const QString copy = written.after == LoanOnly ? u"Paper copy %1, removed before, is not coming back from %2: written off on %3"_s
                                                   : u"Paper copy %1 is not coming back from %2: written off on %3 and removed"_s;
    const QString book = written.after == KeepsFile  ? u" The book stays, as its file."_s
                         : written.after == Wishlist ? u" The book stays, on the wishlist."_s
                                                     : QString();
    return (copy + u"; loan %4 stays in the history.%5"_s).arg(loan.copy).arg(loan.borrower, said(loan.ended), loan.id, book);
}

int writeOff(const Library &library, const Asked &asked) {
    const auto on = dayOf(*asked.parser, u"on"_s);
    if (!on)
        return CliOutput::fail(on.error());
    const auto written = LoanOps::writeOff(library, asked.words.first(), *on);
    if (!written)
        return CliOutput::refuse(written.error(), asked.json, hintFor(written.error()));
    if (!asked.json) {
        CliOutput::print(stdout, told(*written));
        return 0;
    }
    QJsonObject loan = written->loan.toJson(*on);
    loan.insert("book_after", afterName(written->after));
    CliOutput::printJson(loan);
    return 0;
}

int correct(const Library &library, const Asked &asked) {
    const auto day = dayOf(*asked.parser, u"as-of"_s);
    const auto lent = correctedDay(*asked.parser, u"lent"_s, false);
    const auto due = correctedDay(*asked.parser, u"due"_s, true);
    const auto ended = correctedDay(*asked.parser, u"ended"_s, true);
    if (!day)
        return CliOutput::fail(day.error());
    for (const auto *corrected : {&lent, &due, &ended})
        if (!*corrected)
            return CliOutput::fail(corrected->error());
    const auto given = [&asked](const char *option) {
        return asked.parser->isSet(option) ? std::optional(asked.parser->value(option)) : std::nullopt;
    };
    const auto loan = LoanOps::correct(library, asked.words.first(),
                                       {.borrower = given("borrower"), .lent = *lent, .note = given("note"), .due = *due, .ended = *ended});
    return answer(loan, asked, *day, [&library, day = *day](const Loan &corrected) { return line(library, corrected, day); });
}

int remove(const Library &library, const Asked &asked) {
    const auto loan = LoanOps::remove(library, asked.words.first());
    if (!loan)
        return CliOutput::refuse(loan.error(), asked.json, hintFor(loan.error()));
    if (asked.json)
        CliOutput::printJson(QJsonObject{{"removed", loan->id}});
    else
        CliOutput::print(stdout, u"Removed the loan %1 to %2 from the history."_s.arg(loan->id, loan->borrower));
    return 0;
}

int rename(const Library &library, const Asked &asked) {
    const auto rewritten = LoanOps::renameBorrower(library, asked.words.first(), asked.words.last());
    if (!rewritten)
        return CliOutput::refuse(rewritten.error(), asked.json);
    const QString name = asked.words.last().simplified();
    if (asked.json)
        CliOutput::printJson(QJsonObject{{"borrower", name}, {"rewritten", static_cast<qint64>(*rewritten)}});
    else
        CliOutput::print(stdout, u"Loans rewritten to %1: %2."_s.arg(name).arg(*rewritten));
    return 0;
}

// A verb, how many words it takes after it, and what it does.
struct Verb {
    QLatin1StringView name;
    qsizetype least = 0, most = 0;
    int (*run)(const Library &library, const Asked &asked) = nullptr;
};
constexpr std::array verbs{Verb{""_L1, 0, 0, list},           Verb{"borrowers"_L1, 0, 0, borrowers}, Verb{"lend"_L1, 1, 2, lend},
                           Verb{"return"_L1, 1, 1, takeBack}, Verb{"writeoff"_L1, 1, 1, writeOff},   Verb{"correct"_L1, 1, 1, correct},
                           Verb{"remove"_L1, 1, 1, remove},   Verb{"rename"_L1, 2, 2, rename}};

void describe(QCommandLineParser &parser) {
    parser.setApplicationDescription(
        "List the loans of your paper copies: who has which book, since when, and what is overdue. Those still out are listed; "
        "--all lists the ones that ended too, --book and --borrower one book's or one person's. A loan is named by its id, or "
        "the start of it that the list shows.\n\n"
        "  lend <copy> <borrower>    lend a paper copy (omabook copies <book> gives its number);\n"
        "                            lend <borrower> --book <book> lends the book's one copy at home\n"
        "  return <loan>             the copy came back (--on a day, today when not given)\n"
        "  writeoff <loan>           the copy is not coming back: the loan ends as written off (--on a day) and the\n"
        "                            copy leaves the library; the book stays, on the wishlist when it was its last\n"
        "                            copy and it has no file either\n"
        "  correct <loan>            put right --borrower, --lent, --note, --due or --ended (none takes a due day or an end away)\n"
        "  remove <loan>             take a loan entered by mistake out of the history\n"
        "  borrowers                 the names lent to\n"
        "  rename <name> <new name>  rename a borrower on all their loans; a name in use merges the two\n\n"
        "Loans stay on your own computers: they are in no collection you share or publish.");
    parser.addHelpOption();
    parser.addOption({"json", R"(Print the result as JSON; a refusal as {"error": why, "code": its code}.)"});
    parser.addOption({"library",
                      "Use the library in this folder instead of the current one, for this run only "
                      "(omabook libraries --use changes the one in use).",
                      "folder"});
    parser.addOption({"all", "List the loans that ended too."});
    parser.addOption({"book", "List one book's loans; with lend, lend the book's one copy at home.", "book"});
    parser.addOption({"borrower", "List one person's loans; with correct, who borrowed it.", "name"});
    parser.addOption({"as-of", "The day overdue is reckoned by, as 2026-03-10; today when not given.", "day"});
    parser.addOption({"on",
                      "With lend, the day it was lent; with return, the day it came back; with writeoff, the day it was "
                      "written off. Today when not given.",
                      "day"});
    parser.addOption({"due", "With lend or correct: the day it is due back (with correct, none for no day).", "day"});
    parser.addOption({"note", "With lend or correct: where it was handed over, or anything else to remember.", "text"});
    parser.addOption({"lent", "With correct: the day it was lent.", "day"});
    parser.addOption({"ended", "With correct: the day it came back or was written off; none to have it out again.", "day"});
    parser.addPositionalArgument("verb", "What to do; nothing to list the loans.",
                                 "[lend|return|writeoff|correct|remove|borrowers|rename ...]");
}

} // namespace

int runLoansCli(const QStringList &arguments) {
    QCommandLineParser parser;
    describe(parser);
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = "omabook loans";
    parser.process(rest);
    QStringList words = parser.positionalArguments();
    const QString verb = words.isEmpty() ? QString() : words.takeFirst();
    const auto *const found = std::ranges::find_if(verbs, [&verb](const Verb &one) { return one.name == verb; });
    if (found == verbs.cend() || words.size() < found->least || words.size() > found->most) {
        CliOutput::print(stderr, parser.helpText().trimmed());
        return 1;
    }
    Library library(parser.isSet("library") ? parser.value("library") : Settings().libraryPath());
    library.onBringingUpToDate([](const QString &said) { CliOutput::print(stderr, said); });
    if (QString error; !library.open(&error))
        return CliOutput::fail(error);
    return found->run(library, {.parser = &parser, .words = words, .json = parser.isSet("json")});
}
