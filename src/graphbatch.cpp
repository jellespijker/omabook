#include "graphbatch.h"

#include <QJsonArray>
#include <QThreadPool>
#include <algorithm>
#include <mutex>
#include <ranges>
#include <vector>

#include "airegistry.h"
#include "bookops.h"
#include "formats.h"
#include "graphdescribe.h"
#include "graphlinks.h"
#include "graphtools.h"
#include "settings.h"
#include "styledescribe.h"

namespace {

// Whether a book is taken to its end: asked for, or the book was read.
// A book marked as read elsewhere has no place of its own to stop at.
bool toTheEnd(const Book &book, const GraphBatch::Choice &choice) { return choice.whole || book.status() == "read"; }

// What building a book's graph up to a place sends: its text, and the chapters
// to describe (#342). Nothing for a book up to date.
void count(const Library &library, const Document &document, const GraphPlace &upTo, const GraphBatch::Choice &choice,
           GraphBatch::Plan::Item &item) {
    const auto passages = GraphBuild::passages(document, choice.again ? std::nullopt : GraphBuild::builtTo(library, item.id), upTo);
    const bool describes = choice.describes.value_or(Settings().graphDescribes());
    const auto owed = describes ? GraphDescribe::owed(library, document, upTo, choice.again) : QList<GraphBuild::Passage>();
    if (GraphBuild::size(passages) < GraphBuild::worthAsking && owed.isEmpty()) {
        item.skipped = "Its graph is already up to date.";
        return;
    }
    item.characters = GraphBuild::size(passages) + GraphBuild::size(owed);
    item.requests = static_cast<int>(GraphBuild::chunks(passages).size() + StyleDescribe::requests(owed).size());
}

} // namespace

QJsonObject GraphBatch::Plan::toJson() const {
    QJsonArray array;
    for (const Item &item : items) {
        QJsonObject object{{"id", item.id}, {"title", item.title}, {"characters", item.characters}, {"requests", item.requests}};
        if (!item.skipped.isEmpty())
            object.insert("skipped", item.skipped);
        if (item.connects)
            object.insert("connects", true);
        array << object;
    }
    return {{"books", books}, {"requests", requests}, {"characters", characters}, {"tokens", tokens()}, {"items", array}};
}

QJsonObject GraphBatch::Done::toJson() const {
    return {{"books", books}, {"requests", requests}, {"nodes", nodes}, {"edges", edges}, {"connections", connections}, {"stopped", stopped},
            {"problems", QJsonArray::fromStringList(problems)}};
}

QList<qint64> GraphBatch::readBooks(const Library &library) {
    QList<qint64> ids;
    for (const Book &book : library.books())
        if (!book.formats.isEmpty() && (book.status() == "read" || book.status() == "reading"))
            ids << book.id;
    return ids;
}

GraphBatch::Plan GraphBatch::plan(Library &library, const Choice &choice) {
    Plan plan;
    for (const qint64 id : choice.books) {
        Plan::Item item;
        item.id = id;
        const auto book = library.book(id);
        if (!book) {
            item.skipped = "There is no such book.";
            plan.items << item;
            continue;
        }
        item.title = book->meta.title;
        QString error;
        const QString file = BookOps::readableFile(library, id, &error);
        const auto document = file.isEmpty() ? nullptr : Formats::open(file, &error);
        const Progress read = library.progress(id);
        if (!document) {
            item.skipped = book->formats.isEmpty() ? QString("It has no file to read from.") : error;
        } else if (!toTheEnd(*book, choice) && read.percent <= 0) {
            item.skipped = "It hasn't been read yet.";
        } else {
            const GraphPlace upTo = toTheEnd(*book, choice) ? GraphPlace{id, document->count() - 1, 1.0} : GraphPlace{id, read.place};
            count(library, *document, upTo, choice, item);
        }
        if (item.skipped.isEmpty()) {
            // One more request compares the book with the others read, when
            // there are any: the ones before it in this run, or already built.
            if (plan.books > 0 || GraphLinks::company(library, id)) {
                ++item.requests;
                item.connects = true;
            }
            ++plan.books;
            plan.requests += item.requests;
            plan.characters += item.characters;
        }
        plan.items << item;
    }
    return plan;
}

int GraphBatch::jobs(const Settings &settings, std::optional<int> asked) {
    if (asked)
        return std::clamp(*asked, 1, mostJobs);
    if (const int set = settings.graphJobs(); set > 0)
        return set;
    // The graph is read with the quick model: whether it answers on this
    // computer or elsewhere decides how many it is asked at once.
    return AiRegistry::status(settings, Capability::Quick).hosted ? hostedJobs : 1;
}

namespace {

using Said = std::function<void(int, int, const QString &, const GraphBatch::Done &)>;

void add(GraphBatch::Done &into, const GraphBatch::Done &more) {
    into.books += more.books;
    into.requests += more.requests;
    into.nodes += more.nodes;
    into.edges += more.edges;
    into.connections += more.connections;
    into.problems << more.problems;
}

// What the workers of a run share: which book is next, whether it was
// stopped, and the totals, those of the books finished and of the ones under
// way. Everything is under one lock, and `said` is called holding it, so it
// hears one thing at a time and its totals only grow.
class Tally {
public:
    Tally(qsizetype books, int workers, std::function<bool()> stop, Said said)
        : m_books(books), m_live(workers), m_stop(std::move(stop)), m_said(std::move(said)) {}

    // The next book to begin, by its place in the run; none once every book
    // is begun, or the run was stopped.
    std::optional<qsizetype> next() {
        const std::scoped_lock held(m_lock);
        if (haltedHeld() || m_next >= m_books)
            return std::nullopt;
        return m_next++;
    }
    // Whether the run was asked to stop: then no request is sent any more.
    bool halted() {
        const std::scoped_lock held(m_lock);
        return haltedHeld();
    }
    bool stopped() const {
        const std::scoped_lock held(m_lock);
        return m_finished.stopped;
    }
    // The book under way in `slot` has got this far.
    void moved(int slot, qsizetype index, const QString &title, const GraphBatch::Done &book) {
        const std::scoped_lock held(m_lock);
        m_live[slot] = book;
        tell(index, title);
    }
    void finished(int slot, qsizetype index, const QString &title, const GraphBatch::Done &book) {
        const std::scoped_lock held(m_lock);
        m_live[slot] = {};
        add(m_finished, book);
        tell(index, title);
    }
    void problem(const QString &said) {
        const std::scoped_lock held(m_lock);
        m_finished.problems << said;
    }
    GraphBatch::Done result() const {
        const std::scoped_lock held(m_lock);
        return m_finished;
    }

private:
    bool haltedHeld() {
        if (!m_finished.stopped && m_stop && m_stop())
            m_finished.stopped = true;
        return m_finished.stopped;
    }
    void tell(qsizetype index, const QString &title) const {
        if (!m_said)
            return;
        GraphBatch::Done soFar = m_finished;
        for (const GraphBatch::Done &book : m_live)
            add(soFar, book);
        m_said(static_cast<int>(index), static_cast<int>(m_books), title, soFar);
    }

    mutable std::mutex m_lock;
    qsizetype m_books = 0, m_next = 0;
    std::vector<GraphBatch::Done> m_live; // of the book under way in each slot
    GraphBatch::Done m_finished;
    std::function<bool()> m_stop;
    Said m_said;
};

// What every worker of a run builds from: the books, as chosen, and the model.
struct Run {
    QList<GraphBatch::Plan::Item> work;
    GraphBatch::Choice choice;
    GraphBuild::Asker ask;
};

// Builds one book's graph, then what it connects to in the others read:
// what that added, by itself.
GraphBatch::Done buildBook(Library &library, const Run &run, Tally &tally, int slot, qsizetype index) {
    const GraphBatch::Plan::Item &item = run.work.at(index);
    GraphBatch::Done mine;
    const auto book = library.book(item.id);
    if (!book)
        return mine;
    // Stopping is saying no to the next request: the build ends there,
    // with what was answered so far in the graph and marked as built.
    // It has GraphBuild::Asker's shape, which every model of the graph takes.
    // ast-grep-ignore: prefer-expected-over-error-out-param
    const GraphBuild::Asker asker = [&run, &tally](const AiRequest &request, QString *answer, QString *error) {
        if (tally.halted()) {
            *error = "Stopped.";
            return false;
        }
        return run.ask(request, answer, error);
    };
    const GraphOps::Goal goal{.whole = toTheEnd(*book, run.choice), .again = run.choice.again, .describes = run.choice.describes};
    const QJsonObject built = GraphOps::build(library, item.id, goal, asker, [&](const GraphBuild::Built &now) {
        tally.moved(slot, index, item.title, {.requests = now.requests, .nodes = now.nodes, .edges = now.edges});
    });
    mine = {.books = 1,
            .requests = built.value("requests").toInt(),
            .nodes = built.value("nodes").toInt(),
            .edges = built.value("edges").toInt()};
    if (!tally.stopped() && !built.contains("error")) {
        const GraphLinks::Connected connected = GraphLinks::connect(library, item.id, asker, run.choice.again);
        mine.requests += connected.asked ? 1 : 0;
        mine.nodes += connected.topics;
        mine.edges += connected.links + 2 * connected.topics;
        mine.connections += connected.links + connected.topics;
        if (!connected.problem.isEmpty() && !tally.stopped())
            mine.problems << item.title + ": " + connected.problem;
    }
    for (const auto &problem : built.value("problems").toArray())
        if (!tally.stopped() || !problem.toString().endsWith("Stopped."))
            mine.problems << item.title + ": " + problem.toString();
    if (built.contains("error"))
        mine.problems << item.title + ": " + built.value("error").toString();
    return mine;
}

// One worker: takes the next book not yet begun, until none is left.
void buildBooks(Library &library, const Run &run, Tally &tally, int slot) {
    while (const std::optional<qsizetype> index = tally.next())
        tally.finished(slot, *index, run.work.at(*index).title, buildBook(library, run, tally, slot, *index));
}

} // namespace

GraphBatch::Done GraphBatch::run(Library &library, const Choice &choice, const GraphBuild::Asker &ask, const std::function<bool()> &stop,
                                 const std::function<void(int, int, const QString &, const Done &)> &said) {
    const Plan planned = plan(library, choice);
    const auto work = planned.items | std::views::filter([](const Plan::Item &item) { return item.skipped.isEmpty(); })
                      | std::ranges::to<QList<Plan::Item>>();
    const int workers = static_cast<int>(std::clamp<qsizetype>(work.size(), 1, std::clamp(choice.jobs, 1, mostJobs)));
    Tally tally(work.size(), workers, stop, said);
    const Run run{.work = work, .choice = choice, .ask = ask};
    if (workers == 1) {
        buildBooks(library, run, tally, 0);
        return tally.result();
    }
    // Each worker on a library of its own (SQLite connections are per
    // thread); the library's write turns keep their writes apart.
    QThreadPool pool;
    pool.setMaxThreadCount(workers);
    const QString root = library.root();
    for (int slot = 0; slot < workers; ++slot)
        pool.start([&, slot] {
            Library own(root);
            QString error;
            if (own.open(&error))
                buildBooks(own, run, tally, slot);
            else
                tally.problem(error);
        });
    pool.waitForDone();
    return tally.result();
}
