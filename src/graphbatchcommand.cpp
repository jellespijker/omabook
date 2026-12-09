#include "graphbatchcommand.h"

#include "airegistry.h"
#include "bookops.h"
#include "graphbatch.h"
#include "graphprint.h"
#include "settings.h"

namespace {

using GraphPrint::print;

GraphBatch::Choice choiceOf(const Library &library, const QCommandLineParser &parser, const QStringList &words) {
    GraphBatch::Choice choice;
    for (const QString &word : words.mid(1))
        choice.books << word.toLongLong();
    if (parser.isSet("read"))
        choice.books += GraphBatch::readBooks(library);
    if (parser.isSet("query"))
        for (const Book &book : library.books(parser.value("query")))
            choice.books << book.id;
    choice.whole = parser.isSet("all");
    choice.again = parser.isSet("again");
    choice.jobs = GraphBatch::jobs(Settings(), parser.isSet("jobs") ? std::optional(parser.value("jobs").toInt()) : std::nullopt);
    return choice;
}

GraphCommands::Kept estimate(Library &library, const GraphBatch::Choice &choice) {
    const GraphBatch::Plan planned = GraphBatch::plan(library, choice);
    return {planned.toJson(), [planned](const QJsonObject &) {
                for (const GraphBatch::Plan::Item &item : planned.items)
                    print(stdout, QString("%1\t%2\t%3")
                                      .arg(item.id)
                                      .arg(item.title, item.skipped.isEmpty() ? QString("%1 requests").arg(item.requests) : item.skipped));
                print(stdout,
                      QString("%1 books, %2 requests, about %3 tokens.").arg(planned.books).arg(planned.requests).arg(planned.tokens()));
            }};
}

} // namespace

GraphCommands::Kept GraphCommands::buildBooks(Library &library, const QCommandLineParser &parser, const QStringList &words, bool json) {
    const GraphBatch::Choice choice = choiceOf(library, parser, words);
    if (parser.isSet("estimate"))
        return estimate(library, choice);
    const auto ask = [](const AiRequest &request, QString *reply, QString *why) { return BookOps::ask(request, reply, why); };
    if (!json && choice.jobs > 1)
        print(stderr, QString("Building %1 books at once.").arg(choice.jobs));
    const GraphBatch::Done done =
        GraphBatch::run(library, choice, ask, {}, [json](int index, int total, const QString &title, const GraphBatch::Done &soFar) {
            if (!json)
                print(stderr, QString("%1 of %2, %3: %4 books done, %5 things and %6 relations so far")
                                  .arg(index + 1)
                                  .arg(total)
                                  .arg(title)
                                  .arg(soFar.books)
                                  .arg(soFar.nodes)
                                  .arg(soFar.edges));
        });
    QJsonObject answer = done.toJson();
    answer.insert("jobs", choice.jobs);
    return {answer, [done](const QJsonObject &) {
                for (const QString &said : done.problems)
                    print(stderr, said);
                print(stdout, QString("%1 books: %2 things and %3 relations, in %4 requests.")
                                  .arg(done.books)
                                  .arg(done.nodes)
                                  .arg(done.edges)
                                  .arg(done.requests));
            }};
}

std::optional<GraphCommands::Kept> GraphCommands::jobs(const QStringList &words) {
    Settings settings;
    const QString said = words.value(1);
    bool number = false;
    const int asked = said.toInt(&number);
    if (said == "auto")
        settings.setGraphJobs(0);
    else if (number && asked >= 1 && asked <= GraphBatch::mostJobs)
        settings.setGraphJobs(asked);
    else if (!said.isEmpty())
        return std::nullopt;
    const int set = settings.graphJobs();
    const bool hosted = AiRegistry::status(settings, Capability::Quick).hosted;
    const QJsonObject answer{
        {"jobs", GraphBatch::jobs(settings)}, {"setting", set > 0 ? QJsonValue(set) : QJsonValue("auto")}, {"hosted", hosted}};
    return Kept{answer, [](const QJsonObject &answer) {
                    const int jobs = answer.value("jobs").toInt();
                    const QString books = jobs == 1 ? QString("one book at a time") : QString("%1 books at once").arg(jobs);
                    if (answer.value("setting").isString())
                        print(stdout, QString("Graphs are built for %1, left to Omabook: the AI answers %2.")
                                          .arg(books, answer.value("hosted").toBool() ? "elsewhere" : "on this computer"));
                    else
                        print(stdout,
                              QString("Graphs are built for %1, as set. Leave it to Omabook with: omabook graph jobs auto").arg(books));
                }};
}
