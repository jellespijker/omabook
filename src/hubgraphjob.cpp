#include "hubgraphjob.h"

#include <QEventLoop>
#include <QFileInfo>
#include <QTimer>
#include <algorithm>
#include <chrono>

#include "aicall.h"
#include "airegistry.h"
#include "bookops.h"
#include "formats.h"
#include "graphdescribe.h"
#include "graphlinks.h"
#include "library.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

// How often a request under way looks whether the job was cancelled.
constexpr auto looking = std::chrono::milliseconds(200);

} // namespace

std::expected<QString, Failure> HubGraphJob::asked(const Settings &settings, const AiRequest &request, const std::atomic_bool &stop) {
    auto provider = AiRegistry::answers(settings);
    if (!provider)
        return std::unexpected(provider.error());
    AiCall call(std::move(*provider));
    QEventLoop loop;
    std::expected<QString, Failure> answer = std::unexpected(Failure(Failure::Code::HubWorkCancelled));
    bool over = false; // it may be told before the loop runs
    QObject::connect(&call, &AiCall::done, &loop, [&](const QString &text) {
        answer = text;
        over = true;
        loop.quit();
    });
    QObject::connect(&call, &AiCall::failed, &loop, [&](const Failure &failure) {
        answer = std::unexpected(failure);
        over = true;
        loop.quit();
    });
    QTimer watch;
    QObject::connect(&watch, &QTimer::timeout, &loop, [&] {
        if (!stop)
            return;
        call.cancel();
        answer = std::unexpected(Failure(Failure::Code::HubWorkCancelled));
        loop.quit();
    });
    watch.start(looking);
    call.ask(request);
    if (!over)
        loop.exec();
    return answer;
}

HubGraphJob::Built HubGraphJob::buildWhole(Library &library, const Document &document, qint64 book, const GraphBuild::Asker &ask,
                                           const std::function<void(int requests)> &said) {
    const GraphPlace end{book, document.count() - 1, 1.0};
    const GraphBuild::Built built = GraphBuild::build(library, document, book, end, ask,
                                                      {.said =
                                                           [&said](const GraphBuild::Built &now) {
                                                               if (said)
                                                                   said(now.requests);
                                                           },
                                                       // A hub asks Wikidata nothing (#321).
                                                       .lookUp = false});
    Built done{.requests = built.requests, .nodes = built.nodes, .edges = built.edges, .complete = built.complete};
    if (!built.complete)
        return done;
    const GraphLinks::Connected connected = GraphLinks::connect(library, book, ask);
    done.requests += connected.asked ? 1 : 0;
    done.nodes += connected.topics;
    done.edges += connected.links + 2 * connected.topics;
    return done;
}

int HubGraphJob::describe(const Library &library, const Document &document, qint64 book, const GraphBuild::Asker &ask, bool describes) {
    const auto upTo = GraphBuild::builtTo(library, book);
    return upTo ? GraphDescribe::after(library, document, *upTo, ask, describes).requests : 0;
}

std::optional<std::pair<QString, QString>> HubGraphJob::fileOf(const Library &library, qint64 book) {
    QString error;
    const QString path = BookOps::readableFile(library, book, &error);
    if (path.isEmpty())
        return std::nullopt;
    const QList<FormatFile> files = library.formatFiles(book);
    const auto file = std::ranges::find_if(
        files, [&path](const FormatFile &one) { return QFileInfo(one.path).canonicalFilePath() == QFileInfo(path).canonicalFilePath(); });
    return std::pair{path, file != files.end() && !file->hash.isEmpty() ? file->hash : Library::hashFile(path)};
}
