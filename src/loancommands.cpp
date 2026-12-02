#include "loancommands.h"

#include <QCommandLineParser>
#include <QDate>
#include <QJsonArray>
#include <QJsonObject>
#include <algorithm>
#include <cstdio>
#include <expected>
#include <optional>

#include "clioutput.h"
#include "library.h"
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

int list(const Library &library, const QCommandLineParser &parser) {
    const auto day = dayOf(parser, u"as-of"_s);
    if (!day)
        return CliOutput::fail(day.error());
    const QList<Loan> every = Loans::all(library);
    const QList<Loan> shown = parser.isSet("all") ? every : Loans::out(every);
    if (!parser.isSet("json")) {
        for (const Loan &loan : shown)
            CliOutput::print(stdout, line(library, loan, *day));
        return 0;
    }
    QJsonArray loans;
    QJsonArray books;
    for (const Loan &loan : shown) {
        QJsonObject one = loan.toJson(*day);
        const auto book = library.book(loan.book);
        one.insert("title", book ? book->meta.title : QString());
        loans << one;
    }
    // How much of each book is out, as the shelf says it.
    const QHash<qint64, LoanSummary> summaries = Loans::summaries(library, *day);
    QList<qint64> lent = summaries.keys();
    std::ranges::sort(lent);
    for (const qint64 book : std::as_const(lent)) {
        QJsonObject one = summaries.value(book).toJson();
        one.insert("book", book);
        books << one;
    }
    CliOutput::printJson(QJsonObject{{"as_of", said(*day)}, {"loans", loans}, {"books", books}});
    return 0;
}

int lend(const Library &library, const QCommandLineParser &parser) {
    const QStringList words = parser.positionalArguments();
    if (const auto why = Numbers::notNumbers({words.at(1)}))
        return CliOutput::fail(*why);
    const auto on = dayOf(parser, u"on"_s);
    if (!on)
        return CliOutput::fail(on.error());
    const std::expected<QDate, QString> due = parser.isSet("due") ? dayOf(parser, u"due"_s) : QDate();
    if (!due)
        return CliOutput::fail(due.error());
    const auto loan = Loans::lend(
        library, {.copy = words.at(1).toLongLong(), .borrower = words.at(2), .lent = *on, .note = parser.value("note"), .due = *due});
    if (!loan)
        return CliOutput::fail(loan.error().text());
    if (parser.isSet("json"))
        CliOutput::printJson(loan->toJson(*on));
    else
        CliOutput::print(stdout, u"Lent paper copy %1 to %2 on %3: loan %4."_s.arg(loan->copy).arg(loan->borrower, said(*on), loan->id));
    return 0;
}

} // namespace

int runLoansCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription("List the loans of your paper copies: who has which book, since when, and what is overdue. "
                                     "Those still out are listed; --all lists the ones that ended too. With lend, record that a "
                                     "paper copy (omabook copies <book> gives its number) was lent to someone. Loans stay on your "
                                     "own computers: they are in no collection you share or publish.");
    parser.addHelpOption();
    parser.addOption({"json", "Print the result as JSON."});
    parser.addOption({"library",
                      "Use the library in this folder instead of the current one, for this run only "
                      "(omabook libraries --use changes the one in use).",
                      "folder"});
    parser.addOption({"all", "List the loans that ended too."});
    parser.addOption({"as-of", "The day overdue is reckoned by, as 2026-03-10; today when not given.", "day"});
    parser.addOption({"on", "With lend: the day the copy was lent; today when not given.", "day"});
    parser.addOption({"due", "With lend: the day it is due back.", "day"});
    parser.addOption({"note", "With lend: where it was handed over, or anything else to remember.", "text"});
    parser.addPositionalArgument("lend", "Lend a paper copy, by its number, to someone, by name.", "[lend <copy> <borrower>]");
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = "omabook loans";
    parser.process(rest);
    const QStringList words = parser.positionalArguments();
    const bool lends = words.value(0) == "lend"_L1 && words.size() == 3;
    if (!words.isEmpty() && !lends) {
        CliOutput::print(stderr, parser.helpText().trimmed());
        return 1;
    }
    Library library(parser.isSet("library") ? parser.value("library") : Settings().libraryPath());
    library.onBringingUpToDate([](const QString &said) { CliOutput::print(stderr, said); });
    if (QString error; !library.open(&error))
        return CliOutput::fail(error);
    return lends ? lend(library, parser) : list(library, parser);
}
