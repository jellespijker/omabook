#include "referencecommands.h"

#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <expected>
#include <print>
#include <tuple>

#include "library.h"
#include "referenceops.h"
#include "referenceworks.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

using Answer = std::expected<QJsonObject, QString>;

constexpr auto usage = "Usage: omabook graph lookup [thing] [--pick <id>|--refuse] [--work <work>]\n\n"
                       "The things of the graph a reference work found several pages of, which wait for your word: nothing of\n"
                       "them is placed until you say which page a thing is, or that it is none of them.\n\n"
                       "  graph lookup                                 What waits, with the pages found\n"
                       "  graph lookup <thing> --pick <id>             The thing is that page: its claims are placed\n"
                       "  graph lookup <thing> --refuse                The thing is none of them\n\n"
                       "A thing is given by its number, or its name. --work names the reference work where two wait on one thing.";

void printLine(FILE *stream, const QString &text) {
    std::println(stream, "{}", qPrintable(text));
    std::ignore = fflush(stream); // Nothing better to do when the terminal is gone.
}

// What waits, in lines a person reads.
[[nodiscard]] QStringList said(const QJsonObject &answer) {
    if (answer.contains("refused"_L1))
        return {u"%1  %2: none of the pages of %3, as you said."_s.arg(answer.value("thing"_L1).toInteger())
                    .arg(answer.value("name"_L1).toString(), answer.value("work"_L1).toString())};
    if (answer.contains("placed"_L1))
        return {u"%1  %2: %3 claims of %4 placed."_s.arg(answer.value("thing"_L1).toInteger())
                    .arg(answer.value("placed"_L1).toInt())
                    .arg(answer.value("name"_L1).toString(), answer.value("work"_L1).toString())};
    QStringList told;
    for (const auto &value : answer.value("waiting"_L1).toArray()) {
        const QJsonObject one = value.toObject();
        told << u"%1  %2: which page of %3 is it? (--pick <id>, or --refuse)"_s.arg(one.value("thing"_L1).toInteger())
                    .arg(one.value("name"_L1).toString(), one.value("work"_L1).toString());
        for (const auto &page : one.value("candidates"_L1).toArray())
            told << u"  %1  %2"_s.arg(page.toObject().value("id"_L1).toString(), page.toObject().value("title"_L1).toString());
    }
    return told.isEmpty() ? QStringList{u"No thing waits for your word."_s} : told;
}

// A thing by its number, or the name of one that waits.
[[nodiscard]] qint64 thingNamed(const Library &library, const QString &word) {
    bool number = false;
    if (const qint64 id = word.toLongLong(&number); number)
        return id;
    for (const auto &value : ReferenceOps::waiting(library, ReferenceWorks::all()).value("waiting"_L1).toArray())
        if (value.toObject().value("name"_L1).toString().compare(word.simplified(), Qt::CaseInsensitive) == 0)
            return value.toObject().value("thing"_L1).toInteger();
    return 0;
}

[[nodiscard]] Answer asked(const Library &library, const QStringList &words, const QCommandLineParser &parser) {
    if (words.isEmpty())
        return ReferenceOps::waiting(library, ReferenceWorks::all());
    const qint64 thing = thingNamed(library, words.join(u' '));
    const QString work = parser.value(u"work"_s);
    if (parser.isSet(u"refuse"_s))
        return ReferenceOps::refuse(library, thing, work, ReferenceWorks::all());
    if (parser.isSet(u"pick"_s))
        return ReferenceOps::pick(library, thing, work, parser.value(u"pick"_s), ReferenceWorks::all());
    return std::unexpected(QString::fromLatin1(usage));
}

} // namespace

int runReferenceCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription(QString::fromLatin1(usage));
    parser.addOption({"json", "Print the result as JSON."});
    parser.addOption({"library", "Use the library in this folder instead of the current one, for this run only.", "folder"});
    parser.addOption({"pick", "The page the thing is, by its id.", "id"});
    parser.addOption({"refuse", "The thing is none of the pages found."});
    parser.addOption({"work", "The reference work, where two wait on the thing.", "work"});
    parser.addOption({{"h", "help"}, "Show this help."});
    QStringList rest = arguments;
    rest.removeAt(1);
    parser.process(rest);
    if (parser.isSet(u"help"_s)) {
        printLine(stdout, QString::fromLatin1(usage));
        return 0;
    }
    Library library(parser.isSet(u"library"_s) ? parser.value(u"library"_s) : Settings().libraryPath());
    QString error;
    if (!library.open(&error)) {
        printLine(stderr, error);
        return 1;
    }
    const Answer answer = asked(library, parser.positionalArguments().mid(1), parser); // past "lookup"
    if (!answer) {
        printLine(stderr, answer.error());
        return 1;
    }
    if (parser.isSet(u"json"_s))
        printLine(stdout, QString::fromUtf8(QJsonDocument(*answer).toJson(QJsonDocument::Indented)).trimmed());
    else
        printLine(stdout, said(*answer).join(u'\n'));
    return 0;
}
