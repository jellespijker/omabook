#include "aiupdatework.h"

#include <algorithm>
#include <memory>

#include "bookops.h"
#include "formats.h"
#include "graphcontext.h"
#include "graphkeep.h"
#include "graphlinks.h"
#include "graphtimespass.h"
#include "historylookup.h"
#include "referencelookup.h"
#include "settings.h"
#include "styleprofile.h"

namespace {

using AiUpdateWork::builtOf;
using AiUpdateWork::Run;
using AiUpdateWork::Span;
using AiVersions::Feature;

[[nodiscard]] AiVersions::Record recordOf(const Library &library, qint64 book, Feature feature) {
    return AiVersions::of(library, book, feature)
        .value_or(AiVersions::Record{.version = AiVersions::unrecorded(library, book, feature), .to = {}, .older = {}});
}

// The stretch of a feature still older than this version; nothing when none is.
[[nodiscard]] std::optional<Span> olderOf(const Library &library, qint64 book, Feature feature, const BookPlace &built) {
    const AiVersions::Record record = recordOf(library, book, feature);
    if (record.version < AiVersions::current(feature))
        return Span{.from = record.version, .done = {}, .until = built, .end = built};
    if (record.older)
        return Span{.from = record.older->version, .done = record.older->done, .until = record.older->until, .end = record.older->until};
    return std::nullopt;
}

// That stretch as far as the reader may have it sent; nothing when none of it is.
[[nodiscard]] std::optional<Span> sendable(std::optional<Span> span, const std::optional<GraphPlace> &reader) {
    if (!span || !reader)
        return std::nullopt;
    span->end = std::min(span->until, reader->inBook());
    if (span->done && !(*span->done < span->end))
        return std::nullopt;
    return span;
}

// Keeps that the newer version now goes as far as `to` of a stretch.
void advance(const Library &library, qint64 book, Feature feature, const Span &span, const BookPlace &to) {
    AiVersions::Record record = recordOf(library, book, feature);
    record.version = AiVersions::current(feature);
    record.older.reset();
    if (to < span.until)
        record.older = AiVersions::Older{.version = span.from, .done = to, .until = span.until};
    if (feature == Feature::Graph || feature == Feature::Chronology)
        record.to = builtOf(library, book);
    AiVersions::write(library, book, feature, record);
}

// Asks one thing, when the plan still has a request for this book and nobody said stop.
[[nodiscard]] std::optional<QString> ask(Run &run, const AiRequest &request) {
    if (run.ended)
        return std::nullopt;
    if (run.stop && run.stop()) {
        run.done.stopped = true;
        run.ended = true;
        return std::nullopt;
    }
    if (run.sent >= run.item.requests) {
        run.ended = true;
        return std::nullopt;
    }
    QString answer;
    QString error;
    if (!run.ask(request, &answer, &error)) {
        run.done.problems << run.item.title + ": " + error;
        run.ended = true;
        return std::nullopt;
    }
    ++run.sent;
    ++run.done.requests;
    return answer;
}

void unread(Run &run, int section) {
    run.done.problems << run.item.title + ": " + Failure{Failure::Code::AnswerUnread, {QString::number(section + 1)}}.text();
}

// The graph read again, which says of the times of its events too.
void readAgain(Run &run, const Span &span, const std::optional<Span> &chronology, const Document &document) {
    const qint64 book = run.item.book;
    const auto keptUpTo = [&](const BookPlace &to) {
        advance(run.library, book, Feature::Graph, span, to);
        if (chronology)
            advance(run.library, book, Feature::Chronology, *chronology, std::min(to, chronology->end));
    };
    GraphKeep keep(run.library, book, GraphKeep::Mode::Additions);
    for (const auto &chunk : GraphBuild::chunks(GraphBuild::passages(document, span.after(book), span.cap(book)))) {
        const auto answer = ask(run, GraphBuild::request(run.library, book, chunk));
        if (!answer)
            return;
        keep.look();
        {
            // What was read and how far go in together.
            const Library::Batch batch(run.library);
            const GraphBuild::Applied applied = GraphBuild::apply(run.library, book, chunk, *answer, &keep);
            if (!applied.understood)
                unread(run, chunk.first().section);
            run.done.times += applied.times.times;
            keptUpTo({chunk.last().section, chunk.last().to});
        }
        run.said();
    }
    keptUpTo(span.end);
}

// Only the times of the events the graph has.
void dateEvents(Run &run, const Span &span, const Document &document) {
    const qint64 book = run.item.book;
    GraphKeep keep(run.library, book, GraphKeep::Mode::Additions);
    for (const auto &part : GraphTimesPass::parts(run.library, book, document, span.after(book), span.cap(book))) {
        const BookPlace end{part.passages.last().section, part.passages.last().to};
        if (!part.events.isEmpty()) {
            const auto answer = ask(run, GraphTimesPass::request(run.library, book, part));
            if (!answer)
                return;
            keep.look();
            const auto times = GraphTimesPass::apply(run.library, book, part, *answer, keep);
            if (!times)
                unread(run, part.passages.first().section);
            else
                run.done.times += times->times;
        }
        advance(run.library, book, Feature::Chronology, span, end);
        run.said();
    }
    advance(run.library, book, Feature::Chronology, span, span.end);
}

// The things met, looked up in the reference works no further than what was
// sent (#321, #442): the events named as real history dated from Wikidata,
// and the things of a covered book in a plugin's work. Any request to the
// model is the plan's.
void lookUpMet(Run &run, const GraphPlace &cap, const Document &document) {
    const qint64 book = run.item.book;
    const auto works = ReferenceWorks::all();
    if (run.ended || !ReferenceLookup::due(run.library, book, cap, works))
        return;
    const HistoryLookup::Model model = [&run](const AiRequest &request, QString *answer, QString *) {
        const auto got = ask(run, request);
        *answer = got.value_or(QString());
        return got.has_value();
    };
    const auto done = ReferenceLookup::run(
        run.library, book, cap,
        {.passage = HistoryLookup::within(GraphBuild::passages(document, std::nullopt, cap)), .model = model, .stop = run.stop}, works);
    run.done.lookedUp += done.dated + done.placed;
    for (const QString &problem : done.problems)
        if (!problem.isEmpty())
            run.done.problems << run.item.title + ": " + problem;
    run.said();
}

void describeAgain(Run &run, const StyleDescribe::Again &again, const std::optional<BookPlace> &built) {
    const auto asker = [&run](const AiRequest &request) -> std::expected<QString, Failure> {
        if (const auto answer = ask(run, request)) {
            run.said();
            return *answer;
        }
        return std::unexpected(Failure::said({}));
    };
    // How far what was built without descriptions has them now: no further than
    // the first chapter an answer left out, which is asked about again.
    bool gap = false;
    const auto caughtUp = [&](const BookPlace &to) {
        if (again.missing && built && !gap)
            AiVersions::caughtUp(run.library, run.item.book, *built, std::min(to, again.missing->upTo));
    };
    const auto kept = [&](const QList<GraphBuild::Passage> &asked, int described) {
        gap = gap || described < asked.size();
        caughtUp({asked.last().section, asked.last().to});
    };
    const auto done = StyleDescribe::redescribe(run.library, run.item.book, again, asker, [&run] { return run.ended; }, kept);
    if (done && again.missing && !run.ended && done->problems.isEmpty())
        caughtUp(again.missing->upTo);
    if (!done) {
        run.done.problems << run.item.title + ": " + done.error().text();
        return;
    }
    run.done.chapters += done->chapters;
    // What a request that wasn't made has to say is said already.
    for (const QString &problem : done->problems)
        if (!problem.isEmpty())
            run.done.problems << run.item.title + ": " + problem;
}

void compareAgain(Run &run, const GraphPlace &at) {
    GraphKeep keep(run.library, run.item.book, GraphKeep::Mode::Additions);
    const GraphBuild::Asker asker = [&run](const AiRequest &request, QString *answer, QString *) {
        const auto got = ask(run, request);
        *answer = got.value_or(QString());
        return got.has_value();
    };
    const auto connected = GraphLinks::connect(run.library, run.item.book, asker, true, {.at = at, .keep = &keep});
    run.done.connections += connected.links + connected.topics;
    if (connected.asked && !connected.problem.isEmpty())
        run.done.problems << run.item.title + ": " + connected.problem;
    run.said();
}

// All of a book read, nothing of one not begun; with `within`, no further than that.
[[nodiscard]] std::optional<GraphPlace> readerOf(const Library &library, qint64 book, const std::optional<GraphPlace> &within) {
    const GraphContext::Reach reach = GraphContext::reachOf(library, book);
    if (!reach.any)
        return std::nullopt;
    const GraphPlace reader = reach.all ? GraphPlace{book, std::numeric_limits<int>::max(), 1.0} : reach.place;
    return within && within->notAfter(reader) ? *within : reader;
}

// What of a graph and its chronology is older and may be sent.
void graphDue(const Library &library, qint64 book, const BookPlace &built, AiUpdateWork::Due &due) {
    const auto graph = olderOf(library, book, Feature::Graph, built);
    const auto chronology = olderOf(library, book, Feature::Chronology, built);
    due.graph = sendable(graph, due.reader);
    due.chronology = sendable(chronology, due.reader);
    due.ahead = (graph && !due.graph) || (!graph && chronology && !due.chronology);
    // On its own, only where there is an event to date.
    if (due.chronology && !due.graph && !GraphTimesPass::due(library, book, due.chronology->after(book), due.chronology->cap(book)))
        due.chronology.reset();
}

// A book built before, whose things met wait for a plugin's reference work
// installed since: as far as it was built and the reader read.
void lookUpDue(const Library &library, qint64 book, const BookPlace &built, AiUpdateWork::Due &due) {
    if (!due.reader)
        return;
    const GraphPlace at{book, std::min(built, due.reader->inBook())};
    if (ReferenceLookup::requests(library, book, at) > 0)
        due.lookUp = at;
}

void connectionsDue(const Library &library, qint64 book, const BookPlace &built, AiUpdateWork::Due &due) {
    const AiVersions::Record record = recordOf(library, book, Feature::Connections);
    if (!due.reader || record.version >= AiVersions::current(Feature::Connections))
        return;
    const GraphPlace at{book, std::min(built, due.reader->inBook())};
    if (GraphLinks::offer(library, book, at).empty())
        return;
    due.connections = at;
    due.connectionsFrom = record.version;
}

// The chapters of a graph built without their descriptions (before they came
// with it, or with them switched off) that may be sent now.
[[nodiscard]] std::optional<StyleDescribe::Missing> missingDue(const Library &library, qint64 book, const std::optional<BookPlace> &built,
                                                               AiUpdateWork::Due &due) {
    if (!built || !Settings().graphDescribes() || !StyleProfile::readable(library, book))
        return std::nullopt;
    const auto older = AiVersions::styleRecord(library, book, *built).older;
    if (!older)
        return std::nullopt;
    const BookPlace end = due.reader ? std::min(older->until, due.reader->inBook()) : BookPlace{};
    if (!due.reader || (older->done && !(*older->done < end))) {
        due.ahead = true;
        return std::nullopt;
    }
    return StyleDescribe::Missing{.after = older->done, .upTo = end};
}

void styleDue(const Library &library, qint64 book, const std::optional<BookPlace> &built, AiUpdateWork::Due &due) {
    StyleDescribe::Again style{.sections = {}, .upTo = due.reader.value_or(GraphPlace{}), .missing = {}};
    for (const GraphPlace &chapter : StyleProfile::olderChapters(library, book)) {
        if (due.reader && chapter.notAfter(*due.reader))
            style.sections << chapter.section;
        else
            due.ahead = true;
    }
    style.missing = missingDue(library, book, built, due);
    if (!style.sections.isEmpty() || style.missing)
        due.style = style;
}

} // namespace

std::optional<BookPlace> AiUpdateWork::builtOf(const Library &library, qint64 book) {
    std::optional<BookPlace> built;
    if (const auto here = GraphBuild::builtTo(library, book))
        built = here->inBook();
    if (const auto record = AiVersions::of(library, book, Feature::Graph); record && record->to && (!built || *built < *record->to))
        built = record->to;
    return built;
}

QList<Feature> AiUpdateWork::Due::features() const {
    QList<Feature> features;
    for (const auto &[feature, due] :
         {std::pair{Feature::Graph, graph.has_value()}, std::pair{Feature::Chronology, chronology.has_value()},
          std::pair{Feature::Connections, connections.has_value()}, std::pair{Feature::Style, style.has_value()}})
        if (due)
            features << feature;
    return features;
}

QStringList AiUpdateWork::Due::gains() const {
    QStringList said;
    const auto of = [&said](Feature feature, int from) { said << AiVersions::gains(feature, from); };
    if (graph)
        of(Feature::Graph, graph->from);
    if (chronology)
        of(Feature::Chronology, chronology->from);
    if (connections)
        of(Feature::Connections, connectionsFrom);
    // Chapters described before are described by what the newest version says.
    if (style)
        of(Feature::Style, AiVersions::current(Feature::Style) - 1);
    if (lookUp)
        said << QStringLiteral("What a reference work says of the things met in it, each at the chapter it cites.");
    return said;
}

AiUpdateWork::Due AiUpdateWork::dueOf(const Library &library, const Book &book, const std::optional<GraphPlace> &within) {
    Due due;
    if (book.formats.isEmpty())
        return due;
    due.reader = readerOf(library, book.id, within);
    const auto built = builtOf(library, book.id);
    if (built) {
        graphDue(library, book.id, *built, due);
        connectionsDue(library, book.id, *built, due);
        lookUpDue(library, book.id, *built, due);
    }
    styleDue(library, book.id, built, due);
    return due;
}

void AiUpdateWork::Due::keepOnly(const QList<Feature> &named) {
    if (!named.contains(Feature::Graph))
        graph.reset();
    if (!named.contains(Feature::Chronology))
        chronology.reset();
    if (!named.contains(Feature::Connections))
        connections.reset();
    if (!named.contains(Feature::Style))
        style.reset();
}

void AiUpdateWork::bringUp(Run &run, const Due &due) {
    if (!due.any())
        return;
    QString error;
    const auto document = BookOps::open(&run.library, QString::number(run.item.book), &error);
    if (!document) {
        run.done.problems << run.item.title + ": " + error;
        return;
    }
    if (due.graph)
        readAgain(run, *due.graph, due.chronology, *document);
    else if (due.chronology)
        dateEvents(run, *due.chronology, *document);
    if (const auto &read = due.graph ? due.graph : due.chronology)
        lookUpMet(run, read->cap(run.item.book), *document);
    else if (due.lookUp)
        lookUpMet(run, *due.lookUp, *document);
    if (due.style && !run.ended)
        describeAgain(run, *due.style, builtOf(run.library, run.item.book));
    if (due.connections && !run.ended)
        compareAgain(run, *due.connections);
}
