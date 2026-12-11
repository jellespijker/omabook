#include "deviceserver.h"

#include <QJsonDocument>
#include <algorithm>

#include "koreaderbooks.h"
#include "kosyncroutes.h"
#include "library.h"
#include "log.h"
#include "opdsroutes.h"

using namespace Qt::StringLiterals;

DeviceServer::DeviceServer(QString libraryRoot, QObject *parent)
    : QObject(parent), m_root(std::move(libraryRoot)), m_http([this](const HttpRequest &request) { return handle(request); }, this) {}

DeviceServer::DeviceServer(Lend lend, QObject *parent)
    : QObject(parent), m_lend(std::move(lend)), m_http([this](const HttpRequest &request) { return handle(request); }, this) {}

DeviceServer::~DeviceServer() = default;

void DeviceServer::make(Library &library, const Setup &setup) {
    const DeviceOptions &options = setup.options;
    m_books = std::make_unique<KoreaderBooks>(library);
    if (options.opds)
        m_opds = std::make_unique<OpdsRoutes>(library, setup.opdsToken, options.collection);
    if (options.koreaderServe)
        m_kosync = std::make_unique<KosyncRoutes>(library, *m_books, options.koreaderServeUser, setup.koreaderKey,
                                                  [this](qint64 book) { emit readTo(book); });
}

std::expected<QString, Failure> DeviceServer::start(const Setup &setup, const QList<QNetworkInterface> &interfaces) {
    stop();
    const DeviceOptions &options = setup.options;
    if (options.reach == DeviceOptions::Reach::Off || (!options.opds && !options.koreaderServe && !setup.more.answer))
        return QString();
    const auto address = DeviceReach::address(options.reach, interfaces);
    if (!address)
        return std::unexpected(Failure(Failure::Code::NoTailnet));
    if (m_lend) {
        const auto lent = m_lend([this, &setup](Library &library) {
            make(library, setup);
            return HttpResponse{};
        });
        if (!lent)
            return std::unexpected(lent.error());
    } else {
        auto library = std::make_unique<Library>(m_root);
        if (QString why; !library->open(&why))
            return std::unexpected(Failure(Failure::Code::LibraryUnwritable, {why}));
        m_library = std::move(library);
        make(*m_library, setup);
    }
    m_by = setup.by;
    m_more = setup.more;
    m_http.takeBodiesAsSaid(m_more.bodies);
    const auto port = m_http.listen(*address, options.port);
    if (!port) {
        stop();
        if (port.error().code() == Failure::Code::PortTaken)
            return std::unexpected(DeviceServing::taken(*address, options.port, DeviceReach::shown(options.reach, *address, options.port)));
        return std::unexpected(port.error());
    }
    return DeviceReach::shown(options.reach, *address, *port);
}

void DeviceServer::stop() {
    m_http.close();
    m_kosync.reset();
    m_more = {};
    m_opds.reset();
    m_books.reset();
    m_library.reset();
}

DeviceServing::Status DeviceServer::status() const {
    const QDateTime since = QDateTime::currentDateTimeUtc().addDays(-1);
    const auto devices = std::ranges::count_if(m_seen, [&since](const QDateTime &when) { return when >= since; });
    return {.by = m_by, .opds = m_opds != nullptr, .koreader = m_kosync != nullptr, .devices = static_cast<int>(devices)};
}

HttpResponse DeviceServer::handle(const HttpRequest &request) {
    if (request.path == QLatin1StringView(DeviceServing::path)) {
        if (DeviceServing::fromHere(request.peer))
            return HttpResponse::json(200, QJsonDocument(status().toJson()).toJson(QJsonDocument::Compact));
        return {404, "text/plain; charset=utf-8", "Not found", {}, {}};
    }
    m_seen.insert(request.peer.toString(), QDateTime::currentDateTimeUtc());
    if (!m_lend)
        return route(request, *m_library);
    // In the lender's turn: on a hub, no other write meets this one (ADR 0013).
    auto answered = m_lend([this, &request](Library &library) { return route(request, library); });
    if (!answered) {
        qCWarning(lcSync).noquote() << "Couldn't answer" << request.path << "for" << request.peer.toString() << ":"
                                    << answered.error().english();
        return {503, "text/plain; charset=utf-8", "Busy", {}, {}};
    }
    return *std::move(answered);
}

HttpResponse DeviceServer::route(const HttpRequest &request, Library &library) {
    if (m_more.answer) {
        if (auto answer = m_more.answer(request, library))
            return *std::move(answer);
    }
    if (m_opds) {
        if (auto answer = m_opds->answer(request))
            return *std::move(answer);
    }
    if (m_kosync) {
        if (auto answer = m_kosync->answer(request))
            return *std::move(answer);
    }
    qCInfo(lcSync) << request.peer.toString() << "asked for" << request.path << "which isn't served";
    return {404, "text/plain; charset=utf-8", "Not found", {}, {}};
}
