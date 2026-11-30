#include "historyops.h"

#include <QJsonArray>
#include <algorithm>
#include <memory>

#include "bookops.h"
#include "chronology.h"
#include "chronologyhistory.h"
#include "formats.h"
#include "graphcontext.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

constexpr int everyThing = 1'000'000;

// An event as the reader knows it, with where it was first met as far as they read.
struct Seen {
    GraphNode event;
    std::optional<GraphMoment> met; // nowhere for one put in by hand
};

[[nodiscard]] std::expected<Seen, QString> seenOf(const Library &library, qint64 event) {
    const Graph graph(library);
    const GraphKnown known = GraphContext::readerKnows(library);
    const auto told = Chronology::of(graph, event, known);
    if (!told)
        return std::unexpected(Failure(Failure::Code::NoThingNumbered, {QString::number(event)}).text());
    Seen seen{.event = told->event, .met = {}};
    if (const auto standing = Chronology::historyOf(graph.facts(event), known); standing && standing->revealed.place.bookId > 0)
        seen.met = standing->revealed;
    else
        for (const GraphPlace &place : graph.seen(event))
            if (place.bookId > 0 && known(place) && !seen.met)
                seen.met = graph.firstMet(event, place.bookId);
    return seen;
}

// A book's text as far as the reader has read it, for the model to tell namesakes apart.
[[nodiscard]] HistoryLookup::Passage passageOf(const Library &library, qint64 book) {
    const GraphContext::Reach reach = GraphContext::reachOf(library, book);
    if (!reach.any)
        return {};
    QString error;
    const auto document = BookOps::open(&library, QString::number(book), &error);
    if (!document)
        return {};
    const GraphPlace upTo = reach.all ? GraphPlace{book, document->count() - 1, 1.0} : reach.place;
    return HistoryLookup::within(GraphBuild::passages(*document, std::nullopt, upTo));
}

[[nodiscard]] QJsonObject answerOf(const Library &library, qint64 event) {
    const Graph graph(library);
    QJsonObject answer{{"event", event}, {"name", graph.node(event).value_or(GraphNode{}).name}};
    if (const auto standing = Chronology::historyOf(graph.facts(event), GraphContext::readerKnows(library))) {
        QJsonObject note = standing->note.toJson();
        if (standing->note.item)
            note.insert("url", standing->note.item->url());
        answer.insert("history", note);
    }
    return answer;
}

} // namespace

std::expected<QJsonObject, QString> HistoryOps::lookUp(const Library &library, qint64 event, const Model &model) {
    const auto seen = seenOf(library, event);
    if (!seen)
        return std::unexpected(seen.error());
    const auto standing = Chronology::historyOf(Graph(library).facts(event), GraphContext::readerKnows(library));
    const GraphMoment revealed = seen->met.value_or(GraphMoment{});
    const qint64 book = revealed.place.bookId;
    const HistoryLookup::One one{.event = event,
                                 .revealed = revealed,
                                 .name = (standing ? standing->note.name : seen->event.name).left(History::mostName),
                                 .languages = HistoryLookup::languagesOf(library, book)};
    const HistoryLookup::How how{
        .passage = book > 0 && model ? passageOf(library, book) : HistoryLookup::Passage{}, .model = model, .stop = {}};
    if (const auto note = HistoryLookup::ask(library, one, how); !note)
        return std::unexpected(note.error().text());
    return answerOf(library, event);
}

std::expected<QJsonObject, QString> HistoryOps::lookUpBook(const Library &library, qint64 book, const Model &model) {
    if (!library.book(book))
        return std::unexpected(Failure(Failure::Code::NoSuchBook, {QString::number(book)}).text());
    if (!Settings().historyLookup())
        return std::unexpected(Failure(Failure::Code::HistoryLookupOff).text());
    const GraphContext::Reach reach = GraphContext::reachOf(library, book);
    HistoryLookup::Done done;
    if (reach.any) {
        const GraphPlace upTo = reach.all ? GraphPlace{book, std::numeric_limits<int>::max(), 1.0} : reach.place;
        if (HistoryLookup::due(library, book, upTo))
            done = HistoryLookup::run(library, book, upTo, {.passage = passageOf(library, book), .model = model, .stop = {}});
    }
    return QJsonObject{{"book", book},
                       {"looked", done.looked},
                       {"dated", done.dated},
                       {"asked", done.asked},
                       {"problems", QJsonArray::fromStringList(done.problems)}};
}

std::expected<QJsonObject, QString> HistoryOps::pick(const Library &library, qint64 event, const QString &id) {
    if (const auto seen = seenOf(library, event); !seen)
        return std::unexpected(seen.error());
    if (!HistoryLookup::pick(library, event, id))
        return std::unexpected(Failure(Failure::Code::HistoryNoCandidate, {id}).text());
    return answerOf(library, event);
}

std::expected<QJsonObject, QString> HistoryOps::refuse(const Library &library, qint64 event) {
    if (const auto seen = seenOf(library, event); !seen)
        return std::unexpected(seen.error());
    if (!HistoryLookup::refuse(library, event))
        return std::unexpected(Failure(Failure::Code::HistoryNotLookedUp).text());
    return answerOf(library, event);
}

QJsonObject HistoryOps::waiting(const Library &library) {
    const Graph graph(library);
    const GraphKnown known = GraphContext::readerKnows(library);
    QJsonArray list;
    for (const GraphNode &event : graph.find({}, u"event"_s, QString(), everyThing)) {
        const auto standing = Chronology::historyOf(graph.facts(event.id), known);
        if (standing && standing->note.state == History::State::Asked)
            list << answerOf(library, event.id);
    }
    return {{"waiting", list}};
}
