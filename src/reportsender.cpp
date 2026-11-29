#include "reportsender.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <chrono>
#include <unistd.h>

#include "reportevent.h"

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

[[nodiscard]] bool taken(int status) { return status >= 200 && status < 300; }
// Refused for what it is: sending it again would be refused again.
[[nodiscard]] bool refused(int status) { return status >= 400 && status < 500 && status != 429; }

class NetworkTransport final : public Reports::Transport {
public:
    void post(const Reports::Request &request, std::function<void(int)> done) override {
        QNetworkRequest sending(request.url);
        sending.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        sending.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        sending.setTransferTimeout(10s);
        for (const auto &[name, value] : request.headers)
            sending.setRawHeader(name, value);
        QNetworkReply *reply = m_network.post(sending, request.body);
        QObject::connect(reply, &QNetworkReply::finished, reply, [reply, done = std::move(done)] {
            reply->deleteLater();
            done(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt());
        });
    }

private:
    QNetworkAccessManager m_network;
};

} // namespace

std::unique_ptr<Reports::Transport> Reports::networkTransport() { return std::make_unique<NetworkTransport>(); }

Reports::Courier::Courier(Store store, Address address, std::unique_ptr<Transport> transport, std::function<bool()> allowed,
                          QObject *parent)
    : QObject(parent), m_store(std::move(store)), m_runs(m_store.folder()), m_address(std::move(address)),
      m_transport(std::move(transport)), m_allowed(std::move(allowed)) {}

void Reports::Courier::send() {
    if (m_busy)
        return;
    m_busy = true;
    next();
}

void Reports::Courier::next() {
    if (!m_allowed()) {
        rest();
        return;
    }
    // The runs first: reports refused for now, a quota spent, don't hold them up.
    if (nextRun())
        return;
    const QStringList waiting = m_store.waiting();
    if (waiting.isEmpty()) {
        rest();
        return;
    }
    const QString &file = waiting.first();
    const auto event = Store::event(file);
    if (!event) {
        // Not one that can be read, nor ever will be.
        Store::drop(file);
        QMetaObject::invokeMethod(this, &Courier::next, Qt::QueuedConnection);
        return;
    }
    const QByteArray body = envelope(*event, m_store.installId(), QDateTime::currentDateTimeUtc());
    post(body, [this, file, body](int status) { answered(file, body, status); });
}

bool Reports::Courier::nextRun() {
    if (m_runs.files().isEmpty())
        return false;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const auto waiting = m_runs.due(::getpid(), m_store.installId(), now);
    if (!waiting)
        return false;
    post(sessionEnvelope(waiting->run, now), [this, run = *waiting](int status) { answeredRun(run, status); });
    return true;
}

void Reports::Courier::post(const QByteArray &body, std::function<void(int)> done) {
    m_transport->post(
        {.url = m_address.envelope,
         .headers = {{"Content-Type", "application/x-sentry-envelope"},
                     {"User-Agent", "omabook/" OMABOOK_VERSION},
                     {"X-Sentry-Auth", "Sentry sentry_version=7, sentry_client=omabook/" OMABOOK_VERSION ", sentry_key=" + m_address.key}},
         .body = body},
        std::move(done));
}

void Reports::Courier::answered(const QString &file, const QByteArray &body, int status) {
    if (taken(status))
        m_store.sent(file, body);
    else if (refused(status))
        Store::drop(file);
    // No answer, or "not now": it waits for another time.
    if (!taken(status) && !refused(status)) {
        rest();
        return;
    }
    QMetaObject::invokeMethod(this, &Courier::next, Qt::QueuedConnection);
}

void Reports::Courier::answeredRun(const Runs::Waiting &waiting, int status) {
    if (refused(status)) {
        Runs::drop(waiting.file);
    } else if (!taken(status) || !m_runs.sent(waiting.file, waiting.run.revision)) {
        // Where it can't be noted as taken, it is not asked again at once.
        rest();
        return;
    }
    QMetaObject::invokeMethod(this, &Courier::next, Qt::QueuedConnection);
}

void Reports::Courier::rest() {
    m_busy = false;
    emit idle();
}
