#include "mcp.h"

// The tools of the loans of one's paper copies (#375): each names the command
// (loancommands), which does the work and prints JSON, so the two can't come
// apart. A refusal comes back as the command words it, failing the tool.

namespace {

using namespace Mcp;
using namespace Qt::StringLiterals;

// "--name value" for each of these arguments that is given.
[[nodiscard]] QStringList options(const QJsonObject &arguments, std::initializer_list<std::pair<const char *, const char *>> named) {
    QStringList asked;
    for (const auto &[key, option] : named)
        if (const QJsonValue value = arguments.value(QLatin1StringView(key)); !value.isUndefined() && !value.isNull())
            asked << QLatin1StringView(option) << (value.isString() ? value.toString() : value.toVariant().toString());
    return asked;
}

// `omabook loans <words>`: what it answered, or, when it refused ({"error", "code"} with --json), why.
[[nodiscard]] Result loans(const QStringList &words) {
    const Result ran = command(QStringList{u"loans"_s} + words);
    return ran.failed() ? ran : Result::of(ran.data);
}

[[nodiscard]] QJsonObject day(const QString &what) { return string(what + u", as 2026-03-10."_s); }
[[nodiscard]] QJsonObject loanId() {
    return string(u"The loan's id, as loans_list gives it, or the start of it that no other loan's id has."_s);
}

void registerReading() {
    registerTool({"loans_list", "List the loans of paper copies",
                  "Who has which of the user's paper books, since when, where it was handed over, when it is due back, and "
                  "whether that is past (overdue, as of a day). Lists those still out; all true lists the ones that ended "
                  "(returned, or written off) too. Also says, for each book with anything out, how much of it is: "
                  "some_out, all_out or overdue.",
                  schema({{"all", boolean("List the loans that ended too.")},
                          {"book", integer("Only this book's loans, by its number.", 1)},
                          {"borrower", string("Only the loans to this person; the case of the name doesn't matter.")},
                          {"as_of", day(u"The day overdue is reckoned by; today when not given"_s)}}),
                  ReadOnly, [](const QJsonObject &arguments) {
                      QStringList words = options(arguments, {{"book", "--book"}, {"borrower", "--borrower"}, {"as_of", "--as-of"}});
                      if (arguments.value("all"_L1).toBool())
                          words << u"--all"_s;
                      return loans(words);
                  }});
    registerTool({"loan_borrowers", "List the names lent to",
                  "Every name the user's paper books were lent to, each once, in the order of the alphabet: to write a "
                  "borrower the way they were written before.",
                  schema(), ReadOnly, [](const QJsonObject &) { return loans({u"borrowers"_s}); }});
}

void registerLending() {
    registerTool({"loan_lend", "Lend a paper copy",
                  "Records that the user lent one of their paper copies to someone. Name the copy (copies_list gives the "
                  "numbers), or the book, whose one copy at home is then lent; a book with more than one at home is refused "
                  "with their numbers, and so is a copy that is out already. The day is today unless one is given, for a loan "
                  "made earlier.",
                  schema({{"copy", integer("The paper copy's number.", 1)},
                          {"book", integer("The book's number, when no copy is named.", 1)},
                          {"borrower", string("Who borrowed it, as the user calls them; see loan_borrowers.")},
                          {"on", day(u"The day it was lent; today when not given"_s)},
                          {"due", day(u"The day it is due back"_s)},
                          {"note", string("Where it was handed over, or anything else to remember.")}},
                         {"borrower"}),
                  Changes, [](const QJsonObject &arguments) {
                      QStringList words{u"lend"_s};
                      if (arguments.contains("copy"_L1))
                          words << QString::number(arguments.value("copy"_L1).toInteger());
                      words << arguments.value("borrower"_L1).toString();
                      return loans(words + options(arguments, {{"book", "--book"}, {"on", "--on"}, {"due", "--due"}, {"note", "--note"}}));
                  }});
    registerTool({"loan_return", "Take back a lent copy",
                  "Records that a lent paper copy came back, today or on the day given. The loan is kept in the history as returned.",
                  schema({{"loan", loanId()}, {"on", day(u"The day it came back; today when not given"_s)}}, {"loan"}), Changes,
                  [](const QJsonObject &arguments) {
                      return loans(QStringList{u"return"_s, arguments.value("loan"_L1).toString()} + options(arguments, {{"on", "--on"}}));
                  }});
}

void registerWritingOff() {
    registerTool({"loan_write_off", "Write off a lent copy that is not coming back",
                  "Records that a lent paper copy is not coming back: the loan ends as written off, today or on the day given, "
                  "and the copy leaves the library at once. The loan stays in the history and the book stays: of its last copy, "
                  "as its file, or on the wishlist when it has no file either. book_after says which: keeps_copies, keeps_file, "
                  "wishlist, or copy_removed_before when only the loan ended. Ask the user before writing a loan off.",
                  schema({{"loan", loanId()}, {"on", day(u"The day it was written off; today when not given"_s)}}, {"loan"}), Destructive,
                  [](const QJsonObject &arguments) {
                      return loans(QStringList{u"writeoff"_s, arguments.value("loan"_L1).toString()}
                                   + options(arguments, {{"on", "--on"}}));
                  }});
}

void registerCorrecting() {
    registerTool(
        {"loan_correct", "Correct a loan",
         "Puts right what was recorded of a loan: who borrowed it, the day it was lent, the note, the due day, or the "
         "day it ended. What is not given stays. A due or ended of \"none\" takes that day away; with ended none, a "
         "loan that ended is out again.",
         schema({{"loan", loanId()},
                 {"borrower", string("Who borrowed it.")},
                 {"lent", day(u"The day it was lent"_s)},
                 {"note", string("Where it was handed over; empty for none.")},
                 {"due", string("The day it is due back, as 2026-03-10, or none.")},
                 {"ended", string("The day it came back or was written off, as 2026-03-10, or none.")}},
                {"loan"}),
         Changes, [](const QJsonObject &arguments) {
             return loans(
                 QStringList{u"correct"_s, arguments.value("loan"_L1).toString()}
                 + options(arguments,
                           {{"borrower", "--borrower"}, {"lent", "--lent"}, {"note", "--note"}, {"due", "--due"}, {"ended", "--ended"}}));
         }});
    registerTool({"loan_remove", "Remove a loan entered by mistake",
                  "Takes a loan out of the history altogether, as if it was never made: only for one recorded by mistake. A copy "
                  "that came back is recorded with loan_return instead. Ask the user before removing.",
                  schema({{"loan", loanId()}}, {"loan"}), Destructive,
                  [](const QJsonObject &arguments) { return loans({u"remove"_s, arguments.value("loan"_L1).toString()}); }});
    registerTool({"loan_borrower_rename", "Rename a borrower",
                  "Writes a borrower's name anew on all their loans. Renaming to a name already in use makes the two one "
                  "borrower. Names are compared without regard to case.",
                  schema({{"from", string("The name as it is now.")}, {"to", string("The name it becomes.")}}, {"from", "to"}), Changes,
                  [](const QJsonObject &arguments) {
                      return loans({u"rename"_s, arguments.value("from"_L1).toString(), arguments.value("to"_L1).toString()});
                  }});
}

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered = [] {
    registerReading();
    registerLending();
    registerWritingOff();
    registerCorrecting();
    return true;
}();

} // namespace
