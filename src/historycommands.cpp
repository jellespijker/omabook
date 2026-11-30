#include "historycommands.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <expected>
#include <print>
#include <tuple>

#include "bookops.h"
#include "graph.h"
#include "historyops.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

using Answer = std::expected<QJsonObject, QString>;

void printLine(FILE *stream, const QString &text) {
    std::println(stream, "{}", qPrintable(text));
    std::ignore = fflush(stream); // Nothing better to do when the terminal is gone.
}

[[nodiscard]] QString found(const QJsonObject &item) {
    const QJsonObject when = item.value("when"_L1).toObject();
    QString time = when.value("at"_L1).toString();
    if (time.isEmpty())
        time = when.value("from"_L1).toString() + u".."_s + when.value("to"_L1).toString();
    return u"%1  %2, %3: %4"_s.arg(item.value("id"_L1).toString(), item.value("label"_L1).toString(), time,
                                   item.value("description"_L1).toString());
}

// One event's answer, in lines a person reads.
[[nodiscard]] QStringList lines(const QJsonObject &answer) {
    const QJsonObject note = answer.value("history"_L1).toObject();
    const QString state = note.value("state"_L1).toString();
    const QString head = u"%1  %2: "_s.arg(answer.value("event"_L1).toInteger()).arg(answer.value("name"_L1).toString());
    if (state == "found"_L1 || state == "picked"_L1)
        return {head + u"dated from Wikidata."_s, u"  "_s + found(note.value("item"_L1).toObject()),
                u"  "_s + note.value("url"_L1).toString()};
    if (state == "asked"_L1) {
        QStringList told{head + u"which is it? Nothing is placed until you say (--pick <id>, or --refuse)."_s};
        for (const auto &candidate : note.value("candidates"_L1).toArray())
            told << u"  "_s + found(candidate.toObject());
        return told;
    }
    if (state == "none"_L1)
        return {head + u"Wikidata knows no dated event by that name."_s};
    if (state == "refused"_L1)
        return {head + u"none of what was found, as you said."_s};
    return {head + u"not looked up."_s};
}

[[nodiscard]] QStringList said(const QJsonObject &answer) {
    if (answer.contains("history"_L1) || answer.contains("event"_L1))
        return lines(answer);
    if (answer.contains("waiting"_L1)) {
        QStringList told;
        for (const auto &one : answer.value("waiting"_L1).toArray())
            told += lines(one.toObject());
        return told.isEmpty() ? QStringList{u"No event waits for your word."_s} : told;
    }
    if (answer.contains("enabled"_L1))
        return {answer.value("enabled"_L1).toBool() ? u"Looking up dates in Wikidata is on."_s : u"Looking up dates in Wikidata is off."_s};
    QStringList told{u"%1 events looked up: %2 dated, %3 waiting for your word."_s.arg(answer.value("looked"_L1).toInt())
                         .arg(answer.value("dated"_L1).toInt())
                         .arg(answer.value("asked"_L1).toInt())};
    for (const auto &problem : answer.value("problems"_L1).toArray())
        told << problem.toString();
    return told;
}

// An event by its number, or its name.
[[nodiscard]] qint64 eventNamed(const Library &library, const QString &word) {
    bool number = false;
    const qint64 id = word.toLongLong(&number);
    return number ? id : Graph(library).named(u""_s, u"event"_s, word.simplified());
}

[[nodiscard]] Answer asked(const Library &library, const QStringList &words, const QCommandLineParser &parser) {
    const QString first = words.value(0);
    if (words.size() == 1 && (first == "on"_L1 || first == "off"_L1)) {
        Settings().setHistoryLookup(first == "on"_L1);
        return QJsonObject{{"enabled", Settings().historyLookup()}};
    }
    HistoryOps::Model model;
    if (!Settings().aiOff())
        model = [](const AiRequest &request, QString *reply, QString *why) { return BookOps::ask(request, reply, why); };
    if (words.isEmpty() && parser.isSet(u"book"_s))
        return HistoryOps::lookUpBook(library, parser.value(u"book"_s).toLongLong(), model);
    if (words.isEmpty())
        return HistoryOps::waiting(library);
    const qint64 event = eventNamed(library, words.join(u' '));
    if (parser.isSet(u"pick"_s))
        return HistoryOps::pick(library, event, parser.value(u"pick"_s));
    if (parser.isSet(u"refuse"_s))
        return HistoryOps::refuse(library, event);
    return HistoryOps::lookUp(library, event, model);
}

} // namespace

int runLookup(const Library &library, const QStringList &words, const QCommandLineParser &parser) {
    const Answer answer = asked(library, words, parser);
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
