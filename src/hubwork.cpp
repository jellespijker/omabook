#include "hubwork.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QScopeGuard>
#include <algorithm>
#include <ranges>
#include <span>
#include <tuple>
#include <utility>

#include "aicapability.h"
#include "airegistry.h"
#include "formats.h"
#include "graphbatch.h"
#include "graphbuilder.h"
#include "hubclaims.h"
#include "hubgraphjob.h"
#include "hubkeeper.h"
#include "hubrequests.h"
#include "hubsettings.h"
#include "library.h"
#include "log.h"
#include "settings.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

// How many of the jobs done the status tells of.
constexpr qsizetype told = 10;
// How many of the books that wait are opened to reckon what they would send.
constexpr qsizetype reckoned = 12;

// What the settings say now, to tell when they change (#329).
[[nodiscard]] QByteArray digest(const QString &file) {
    QFile read(file);
    return read.open(QIODevice::ReadOnly) ? QCryptographicHash::hash(read.readAll(), QCryptographicHash::Sha256).toHex() : QByteArray();
}

[[nodiscard]] QJsonValue placeJson(const std::optional<GraphPlace> &place) {
    return place ? QJsonValue(QJsonObject{{"section", place->section}, {"fraction", place->fraction}}) : QJsonValue();
}

} // namespace

QString HubWork::Job::key() const { return QStringList{id, hash, Capabilities::name(Capability::Quick), model}.join(u'|'); }

HubWork::HubWork(HubKeeper &keeper, QString stateFolder, QString settingsFile, QString name)
    : m_keeper(keeper), m_log(QDir(stateFolder).filePath(u"work.json"_s)), m_streak(QDir(stateFolder).filePath(u"work-stopped.json"_s)),
      m_scratch(QDir(stateFolder).filePath(u"work"_s)), m_settings(std::move(settingsFile)), m_name(std::move(name)) {}

HubWork::~HubWork() {
    // The worker's copy of a library is its own to close: let it finish first.
    m_stop = true;
    if (m_thread)
        m_thread->wait();
}

bool HubWork::busy() const {
    const std::scoped_lock lock(m_lock);
    return m_running.has_value();
}

HubSchedule::Job HubWork::job() {
    return [this](HubKeeper &) { return look(); };
}

std::expected<QList<HubWork::Job>, Failure> HubWork::due(const QString &model, const HubWorkChoice &choice) {
    QList<Job> jobs;
    const QDateTime now = QDateTime::currentDateTime();
    const auto found = m_keeper.whole([&](std::span<Library *const> libraries) -> std::expected<void, Failure> {
        for (const Library *library : libraries) {
            if (!choice.covers(QFileInfo(library->root()).fileName()))
                continue;
            for (const Book &book : library->books()) {
                if (book.formats.isEmpty())
                    continue;
                const auto file = HubGraphJob::fileOf(*library, book.id);
                if (!file)
                    continue;
                Job job{.library = QFileInfo(library->root()).fileName(),
                        .book = book.id,
                        .id = Spaces::globalId(*library, u"book"_s, book.id),
                        .title = book.meta.title,
                        .hash = file->second,
                        .model = model};
                if (m_log.due(job.key(), now))
                    jobs << std::move(job);
            }
        }
        return {};
    });
    if (!found)
        return std::unexpected(found.error());
    return jobs;
}

std::expected<HubAi::Waiting, Failure> HubWork::waiting() { return waiting(m_choice()); }

std::expected<HubAi::Waiting, Failure> HubWork::waiting(const HubWorkChoice &choice) {
    // No model's name in the key: nothing is logged under it, so every book with a file is listed.
    const auto jobs = due({}, choice);
    if (!jobs)
        return std::unexpected(jobs.error());
    QList<Job> left;
    for (const Job &job : *jobs)
        if (!m_log.settled(job.id + u'|' + job.hash + u'|'))
            left << job;
    HubAi::Waiting waiting{.books = left.size(), .requests = 0, .characters = 0};
    qint64 opened = 0;
    const bool describes = Settings(m_settings).graphDescribes();
    for (qsizetype at = 0, step = std::max<qsizetype>(1, left.size() / reckoned); at < left.size() && opened < reckoned; at += step) {
        const Job &job = left.at(at);
        const auto counted =
            m_keeper.write(job.library, HubKeeper::Moment::None, [&](Library &library) -> std::expected<QJsonObject, Failure> {
                const GraphBatch::Plan plan =
                    GraphBatch::plan(library, {.books = {job.book}, .whole = true, .again = false, .describes = describes});
                waiting.requests += plan.requests;
                waiting.characters += plan.characters;
                return QJsonObject();
            });
        if (!counted)
            return std::unexpected(counted.error());
        ++opened;
    }
    if (opened > 0) {
        waiting.requests = waiting.requests * waiting.books / opened;
        waiting.characters = waiting.characters * waiting.books / opened;
    }
    return waiting;
}

void HubWork::stopForChange() {
    if (!busy())
        return;
    m_dropped = true;
    m_stop = true;
}

std::expected<void, Failure> HubWork::look() {
    if (busy())
        return {};
    HubSettings::startLocal(m_settings);
    const Settings settings(m_settings);
    const CapabilityStatus quick = AiRegistry::status(settings, Capability::Quick);
    {
        const std::scoped_lock lock(m_lock);
        m_unavailable = quick.available ? QJsonObject() : quick.toJson();
    }
    // Settings changed since the work stopped: whatever was wrong may be mended.
    if (m_streak.settingsChanged(digest(m_settings)))
        std::ignore = forgetFailures();
    // Nothing is asked of a model the hub may not use: the status says why.
    if (!quick.available)
        return {};
    const HubWorkChoice choice = m_choice();
    const auto jobs = due(quick.model.isEmpty() ? quick.provider : quick.provider + u'/' + quick.model, choice);
    if (!jobs)
        return std::unexpected(jobs.error());
    // Off, paused, or stopped and not yet time to try one again: they all wait.
    if (!choice.runs(QDateTime::currentDateTime()) || !m_streak.mayStart(QDateTime::currentDateTime())) {
        const std::scoped_lock lock(m_lock);
        m_waiting = *jobs;
        return {};
    }
    for (const auto &[index, job] : std::views::enumerate(*jobs)) {
        const auto started = prepare(job);
        if (!started)
            continue;
        {
            const std::scoped_lock lock(m_lock);
            m_waiting = jobs->mid(index + 1);
        }
        return start(*started);
    }
    const std::scoped_lock lock(m_lock);
    m_waiting.clear();
    return {};
}

std::optional<HubWork::Started> HubWork::prepare(const Job &job) {
    std::optional<Started> started;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const auto planned = m_keeper.write(job.library, HubKeeper::Moment::None, [&](Library &library) -> std::expected<QJsonObject, Failure> {
        // Another of the person's hubs builds it (#196): its graph comes by the sync.
        if (HubClaims::elsewhere(library, job.id, now))
            return QJsonObject();
        const GraphBatch::Plan plan = GraphBatch::plan(
            library, {.books = {job.book}, .whole = true, .again = false, .describes = Settings(m_settings).graphDescribes()});
        const GraphBatch::Plan::Item item = plan.items.value(0);
        const auto file = HubGraphJob::fileOf(library, job.book);
        if (!item.skipped.isEmpty() || !file) {
            note(job, u"skipped"_s, item.skipped);
            return QJsonObject();
        }
        if (const auto claimed = HubClaims::claim(library, job.id, now); !claimed)
            return std::unexpected(claimed.error());
        started = Started{.job = job, .path = file->first, .before = GraphBuild::builtTo(library, job.book), .total = item.requests};
        GraphBuilt::mark(library, job.book, says(GraphBuilt::State::Building));
        return QJsonObject();
    });
    if (!planned)
        failed(job, planned.error());
    return started;
}

std::expected<void, Failure> HubWork::start(const Started &started) {
    auto copy = m_keeper.copy(started.job.library, m_scratch);
    if (!copy) {
        failed(started.job, copy.error());
        return std::unexpected(copy.error());
    }
    m_copy = std::move(*copy);
    m_stop = false;
    {
        const std::scoped_lock lock(m_lock);
        m_running = started;
        m_since = QDateTime::currentDateTime();
        m_done = 0;
    }
    qCInfo(lcHub).noquote() << "Building the graph of" << started.job.title << "in" << started.job.library << "with" << started.job.model;
    m_thread.reset(QThread::create([this, started] {
        const Result result = run(started);
        QMetaObject::invokeMethod(&m_context, [this, started, result] { finish(started, result); }, Qt::QueuedConnection);
    }));
    m_thread->start();
    return {};
}

HubWork::Result HubWork::run(const Started &started) {
    Result result;
    // The copy is opened, and closed, on this thread, whose connection it is.
    const auto closed = qScopeGuard([this] { m_copy.reset(); });
    QString error;
    if (!m_copy->open(&error)) {
        result.failure = Failure(Failure::Code::HubWorkNoCopy, {started.job.library, error});
        return result;
    }
    auto document = Formats::opened(started.path);
    if (!document) {
        result.failure = document.error();
        return result;
    }
    const Settings settings(m_settings);
    const GraphBuild::Asker ask = [&](const AiRequest &request, QString *answer, QString *why) {
        if (m_stop) {
            result.cancelled = true;
            *why = Failure(Failure::Code::HubWorkCancelled).text();
            return false;
        }
        const auto got = HubGraphJob::asked(settings, request, m_stop);
        if (!got) {
            result.failure = got.error();
            *why = got.error().text();
            return false;
        }
        result.answers << *got;
        *answer = *got;
        return true;
    };
    const auto built = HubGraphJob::buildWhole(*m_copy, **document, started.job.book, ask, [this](int requests) {
        const std::scoped_lock lock(m_lock);
        m_done = requests;
    });
    if (built.complete && !result.failure && !result.cancelled) {
        const int more = HubGraphJob::describe(*m_copy, **document, started.job.book, ask, settings.graphDescribes());
        // What the description couldn't do is not the job's failure.
        result.failure.reset();
        const std::scoped_lock lock(m_lock);
        m_done = built.requests + more;
    }
    result.cancelled = result.cancelled || m_stop;
    if (!built.complete && !result.failure && !result.cancelled)
        result.failure = Failure(Failure::Code::HubWorkUnfinished, {started.job.title});
    return result;
}

std::expected<QJsonObject, Failure> HubWork::lay(const Started &started, const QStringList &answers) {
    // After a moment snapshot: a whole book's graph is a change that touches much (#208).
    return m_keeper.write(started.job.library, HubKeeper::Moment::Bulk, [&](Library &library) -> std::expected<QJsonObject, Failure> {
        // Another hub's later claim came by a sync meanwhile (#196): that one's graph is the one kept.
        if (HubClaims::elsewhere(library, started.job.id, QDateTime::currentDateTimeUtc()))
            return std::unexpected(Failure(Failure::Code::HubWorkClaimed, {started.job.title}));
        // A sync brought the same book's graph meanwhile: the answers were to other questions.
        if (GraphBuild::builtTo(library, started.job.book) != started.before)
            return std::unexpected(Failure(Failure::Code::HubWorkChanged, {started.job.title}));
        auto document = Formats::opened(started.path);
        if (!document)
            return std::unexpected(document.error());
        qsizetype next = 0;
        const GraphBuild::Asker again = [&](const AiRequest &, QString *answer, QString *why) {
            if (next >= answers.size()) {
                *why = Failure(Failure::Code::HubWorkChanged, {started.job.title}).text();
                return false;
            }
            *answer = answers.at(next++);
            return true;
        };
        const Library::Batch batch(library);
        const auto built = HubGraphJob::buildWhole(library, **document, started.job.book, again);
        const int described = HubGraphJob::describe(library, **document, started.job.book, again, Settings(m_settings).graphDescribes());
        GraphBuilt::Mark mark = says(GraphBuilt::State::Built);
        if (const auto upTo = GraphBuild::builtTo(library, started.job.book))
            mark.to = upTo->inBook();
        GraphBuilt::mark(library, started.job.book, mark);
        return QJsonObject{{"requests", built.requests + described}, {"nodes", built.nodes}, {"edges", built.edges}};
    });
}

void HubWork::finish(const Started &started, const Result &result) {
    m_thread->wait();
    m_thread.reset();
    QDir(m_scratch).removeRecursively();
    bool goOn = false;
    bool done = false;
    if (result.cancelled && std::exchange(m_dropped, false)) {
        // Let go of for a change to the AI: taken up again by what is set now.
        goOn = true;
    } else if (result.cancelled) {
        note(started.job, u"cancelled"_s, Failure(Failure::Code::HubWorkCancelled).english());
    } else if (result.failure) {
        failed(started.job, *result.failure);
    } else if (const auto laid = lay(started, result.answers); !laid) {
        failed(started.job, laid.error());
        goOn = laid.error().code() == Failure::Code::HubWorkChanged || laid.error().code() == Failure::Code::HubWorkClaimed;
    } else {
        qCInfo(lcHub).noquote() << "The graph of" << started.job.title << "took in" << laid->value("nodes"_L1).toInt() << "things and"
                                << laid->value("edges"_L1).toInt() << "ties.";
        note(started.job, u"done"_s);
        // Back after a stop: what failed for that reason is due again at once.
        if (const auto stoppedBy = m_streak.succeeded()) {
            qCInfo(lcHub) << "The hub's background work goes on again.";
            m_log.forgive(*stoppedBy);
        }
        goOn = done = true;
    }
    m_dropped = false;
    // Not built here after all: a computer may build it as it is read.
    if (!done)
        std::ignore =
            m_keeper.write(started.job.library, HubKeeper::Moment::None, [&](Library &library) -> std::expected<QJsonObject, Failure> {
                GraphBuilt::mark(library, started.job.book, says(GraphBuilt::State::Stopped));
                return QJsonObject();
            });
    {
        const std::scoped_lock lock(m_lock);
        m_running.reset();
    }
    // On to the next book; after a failure, the schedule's next round.
    if (goOn)
        if (const auto next = look(); !next)
            qCWarning(lcHub).noquote() << "The hub's work can't go on:" << next.error().english();
}

bool HubWork::cancel() {
    if (!busy())
        return false;
    m_stop = true;
    return true;
}

void HubWork::failed(const Job &job, const Failure &why) {
    note(job, u"failed"_s, why.english(), why.codeName());
    // Said once: when the work stops, or stops for another reason.
    if (m_streak.failed(why, digest(m_settings), QDateTime::currentDateTime()))
        qCWarning(lcHub).noquote() << "The hub's background work has stopped, as jobs keep failing:" << why.english()
                                   << "What to do:" << HubStreak::advice(why.code()).english();
}

int HubWork::forgetFailures() {
    m_streak.resume();
    return m_log.forgive();
}

int HubWork::retryNow() {
    const int forgiven = forgetFailures();
    lookSoon();
    return forgiven;
}

void HubWork::reconsider() {
    const HubWorkChoice choice = m_choice();
    bool covered = true;
    {
        const std::scoped_lock lock(m_lock);
        covered = !m_running || (choice.runs(QDateTime::currentDateTime()) && choice.covers(m_running->job.library));
    }
    if (!covered)
        stopForChange();
    lookSoon();
}

void HubWork::lookSoon() {
    // After the request is answered: looking goes through every library.
    QMetaObject::invokeMethod(
        &m_context,
        [this] {
            if (const auto looked = look(); !looked)
                qCWarning(lcHub).noquote() << "The hub's work can't go on:" << looked.error().english();
        },
        Qt::QueuedConnection);
}

void HubWork::note(const Job &job, const QString &outcome, const QString &said, const QString &code) {
    // While stopped, a try that fails again is not said again.
    if (outcome != "done"_L1 && outcome != "skipped"_L1 && !m_streak.stopped())
        qCWarning(lcHub).noquote() << "The graph of" << job.title << "in" << job.library << outcome << "-" << said;
    m_log.note(job.key(), {.library = job.library,
                           .id = job.id,
                           .title = job.title,
                           .outcome = outcome,
                           .said = said,
                           .code = code,
                           .at = QDateTime::currentDateTime()});
}

HubWork::Standing HubWork::standing() const {
    Standing standing{.running = std::nullopt, .waiting = {}, .unavailable = false, .failed = m_log.failed()};
    const std::scoped_lock lock(m_lock);
    standing.unavailable = !m_unavailable.isEmpty();
    for (const Job &job : m_waiting)
        standing.waiting.append({.library = job.library, .book = job.book, .title = job.title});
    if (m_running)
        standing.running = Under{.job = {.library = m_running->job.library, .book = m_running->job.book, .title = m_running->job.title},
                                 .done = std::min(m_done, m_running->total),
                                 .total = m_running->total};
    return standing;
}

GraphBuilt::Mark HubWork::says(GraphBuilt::State state) const {
    return {.state = state, .by = m_name, .hub = true, .at = QDateTime::currentDateTime(), .to = {}};
}

QJsonObject HubWork::status() const {
    const QJsonArray last = m_log.latest(told);
    const QList<HubWorkLog::Kept> givenUp = m_log.givenUp();
    QJsonObject stopped = m_streak.toJson();
    const std::scoped_lock lock(m_lock);
    QJsonObject status{{"waiting", m_waiting.size()}, {"last", last}, {"choice", m_choice().toJson(QDateTime::currentDateTime())}};
    if (!stopped.isEmpty()) {
        stopped.insert("waiting"_L1, m_waiting.size());
        status.insert("stopped"_L1, stopped);
    }
    if (!givenUp.isEmpty()) {
        const auto latest = std::ranges::max(givenUp, {}, &HubWorkLog::Kept::at);
        status.insert("given_up"_L1, QJsonObject{{"count", givenUp.size()}, {"title", latest.title}, {"said", latest.said}});
    }
    if (!m_unavailable.isEmpty())
        status.insert("unavailable"_L1, m_unavailable);
    if (m_running)
        status.insert("running"_L1, QJsonObject{{"library", m_running->job.library},
                                                {"book", m_running->job.id},
                                                {"title", m_running->job.title},
                                                {"kind", "graph"},
                                                {"capability", Capabilities::name(Capability::Quick)},
                                                {"model", m_running->job.model},
                                                {"done", std::min(m_done, m_running->total)},
                                                {"total", m_running->total},
                                                {"from", placeJson(m_running->before)},
                                                {"started", m_since.toString(Qt::ISODate)}});
    return status;
}

void HubWork::addTo(HubRequests &requests) {
    requests.add(u"work"_s, [this](const QJsonObject &, HubKeeper &) -> std::expected<QJsonObject, Failure> { return status(); });
    requests.add(u"work-retry"_s, [this](const QJsonObject &asked, HubKeeper &) -> std::expected<QJsonObject, Failure> {
        qCInfo(lcHub).noquote() << asked.value("computer"_L1).toString(u"This hub"_s) << "asked for the work to be tried again.";
        return QJsonObject{{"retried", retryNow()}};
    });
    requests.add(u"work-cancel"_s, [this](const QJsonObject &, HubKeeper &) -> std::expected<QJsonObject, Failure> {
        return QJsonObject{{"cancelled", cancel()}};
    });
}
