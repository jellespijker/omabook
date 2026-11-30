#include "graphbeside.h"

#include "aiversions.h"
#include "graphdescribe.h"
#include "graphlinks.h"
#include "historyjob.h"
#include "log.h"
#include "styledescribe.h"
#include "styleprofile.h"

GraphBuilder::GraphBuilder(Factory factory, LibraryNow library, QObject *parent)
    : QObject(parent), m_factory(std::move(factory)), m_library(std::move(library)) {}

void GraphBuilder::grow(qint64 bookId, const QList<GraphBuild::Passage> &passages, const Growth &growth) {
    const Library *library = m_library ? m_library() : nullptr;
    if (busy() || !library || (passages.isEmpty() && growth.chapters.isEmpty()))
        return;
    m_root = library->root();
    m_bookId = bookId;
    m_chunks = GraphBuild::chunks(passages).mid(0, qMax(1, growth.most));
    m_describe = StyleDescribe::requests(growth.chapters).mid(0, qMax(1, growth.most));
    m_describes = growth.describes;
    m_gap = false;
    m_connect = growth.connect;
    m_passages = passages;
    next();
}

Library *GraphBuilder::holding() const {
    // Not const: it is handed on to be written to.
    Library *library = m_library ? m_library() : nullptr; // NOLINT(misc-const-correctness): returned as it is
    return library && library->root() == m_root && library->book(m_bookId) ? library : nullptr;
}

void GraphBuilder::next() {
    // The call that just answered is still on the stack below this.
    if (m_call)
        m_call.release()->deleteLater();
    Library *library = holding();
    // The last chunk is in: what this session added is compared with the
    // other books once, not chunk by chunk; then the chapters are described.
    if (m_chunks.isEmpty() && (connectNow(library) || describeNow(library)))
        return;
    QString why;
    std::unique_ptr<AiProvider> provider = m_chunks.isEmpty() ? nullptr : m_factory(&why);
    // Another library, or the book gone from it: what was asked is dropped.
    if (!provider || !library) {
        finish(m_library ? m_library() : nullptr, why);
        return;
    }
    const QList<GraphBuild::Passage> chunk = m_chunks.takeFirst();
    m_call = std::make_unique<AiCall>(std::move(provider));
    connect(m_call.get(), &AiCall::done, this, [this, chunk](const QString &answer) {
        if (Library *now = holding()) {
            // An answer that can't be read is passed over like any other
            // part with nothing in it: asking again would cost the same.
            const auto before = GraphBuild::builtTo(*now, m_bookId);
            AiVersions::beginning(*now, m_bookId, before ? std::optional(before->inBook()) : std::nullopt);
            const GraphBuild::Applied applied = GraphBuild::apply(*now, m_bookId, chunk, answer);
            const GraphPlace read{m_bookId, chunk.last().section, chunk.last().to};
            GraphBuild::setBuiltTo(*now, m_bookId, read);
            AiVersions::reached(*now, m_bookId, read.inBook());
            emit grown(m_bookId, applied.nodes, applied.edges);
        } else {
            m_chunks.clear();
        }
        next();
    });
    connect(m_call.get(), &AiCall::failed, this, [this](const Failure &failure) {
        // Nothing is marked as built, so the same pages go again next time.
        m_chunks.clear();
        m_describe.clear();
        m_connect = false;
        next();
        emit failed(failure.text());
    });
    emit busyChanged();
    m_call->ask(GraphBuild::request(*library, m_bookId, chunk));
}

// Nothing more is asked. Without descriptions, what the graph took in is noted
// as not described.
void GraphBuilder::finish(const Library *library, const QString &why) {
    if (const Library *held = holding(); held && !m_describes)
        if (const auto built = GraphBuild::builtTo(*held, m_bookId))
            GraphDescribe::passedOver(*held, m_bookId, *built);
    lookUp(library);
    m_chunks.clear();
    m_describe.clear();
    emit busyChanged();
    if (!why.isEmpty())
        emit failed(why);
}

// Asks for the next chapters' descriptions; false when none are left. One that
// fails costs the graph nothing: the next build asks again.
bool GraphBuilder::describeNow(const Library *library) {
    if (!library || m_describe.isEmpty())
        return false;
    std::unique_ptr<AiProvider> provider = m_factory(nullptr);
    if (!provider)
        return false;
    const QList<GraphBuild::Passage> asked = m_describe.takeFirst();
    m_call = std::make_unique<AiCall>(std::move(provider));
    connect(m_call.get(), &AiCall::done, this, [this, asked](const QString &answer) {
        if (const Library *now = holding()) {
            const auto said = StyleDescribe::understood(answer, asked);
            if (said)
                StyleProfile::keepChapters(*now, m_bookId, *said);
            m_gap = m_gap || !said || said->size() < asked.size();
            if (!m_gap)
                GraphDescribe::dealtWith(*now, m_bookId, asked);
            emit grown(m_bookId, 0, 0);
        } else {
            m_describe.clear();
        }
        next();
    });
    connect(m_call.get(), &AiCall::failed, this, [this](const Failure &failure) {
        qCWarning(lcApp).noquote() << "The chapters of book" << m_bookId << "couldn't be described:" << failure.english();
        m_describe.clear();
        next();
    });
    emit busyChanged();
    m_call->ask(StyleDescribe::request(asked));
    return true;
}

// All that could be read is in: its real events are dated, beside the window.
void GraphBuilder::lookUp(const Library *library) {
    if (library && library->root() == m_root && !m_passages.isEmpty())
        HistoryLookup::inBackground(*library, m_bookId, std::exchange(m_passages, {}), m_factory, this,
                                    [this, book = m_bookId] { emit grown(book, 0, 0); });
}

// Asks for the connections across books when there is something new to
// compare; false when there is nothing to ask.
bool GraphBuilder::connectNow(Library *library) {
    if (!std::exchange(m_connect, false) || !library || !GraphLinks::due(*library, m_bookId))
        return false;
    std::unique_ptr<AiProvider> provider = m_factory(nullptr);
    if (!provider)
        return false;
    // Due, so it has a graph.
    const GraphPlace at = GraphBuild::builtTo(*library, m_bookId).value_or(GraphPlace{m_bookId, 0, 0});
    const GraphLinks::Offer offer = GraphLinks::offer(*library, m_bookId, at);
    m_call = std::make_unique<AiCall>(std::move(provider));
    connect(m_call.get(), &AiCall::done, this, [this, at, offer](const QString &answer) {
        if (Library *now = holding()) {
            const GraphLinks::Applied applied = GraphLinks::apply(*now, m_bookId, at, offer, answer);
            GraphLinks::setConnected(*now, m_bookId, at, offer);
            emit grown(m_bookId, applied.topics, applied.links + 2 * applied.topics);
        }
        next();
    });
    // Without an answer nothing is kept, so it is asked again next time.
    connect(m_call.get(), &AiCall::failed, this, [this] { next(); });
    emit busyChanged();
    m_call->ask(GraphLinks::request(*library, m_bookId, offer));
    return true;
}

void GraphBuilder::cancel() {
    m_chunks.clear();
    m_describe.clear();
    m_connect = false;
    if (!m_call)
        return;
    m_call->cancel();
    m_call.release()->deleteLater();
    emit busyChanged();
}
