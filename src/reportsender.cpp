#include "reportsender.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <chrono>

#include "reportevent.h"

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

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
    : QObject(parent), m_store(std::move(store)), m_address(std::move(address)), m_transport(std::move(transport)),
      m_allowed(std::move(allowed)) {}

void Reports::Courier::send() {
    if (m_busy)
        return;
    m_busy = true;
    next();
}

void Reports::Courier::next() {
    const QStringList waiting = m_store.waiting();
    if (waiting.isEmpty() || !m_allowed()) {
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
    const Request request{
        .url = m_address.envelope,
        .headers = {{"Content-Type", "application/x-sentry-envelope"},
                    {"User-Agent", "omabook/" OMABOOK_VERSION},
                    {"X-Sentry-Auth", "Sentry sentry_version=7, sentry_client=omabook/" OMABOOK_VERSION ", sentry_key=" + m_address.key}},
        .body = body};
    m_transport->post(request, [this, file, body](int status) { answered(file, body, status); });
}

void Reports::Courier::answered(const QString &file, const QByteArray &body, int status) {
    const bool taken = status >= 200 && status < 300;
    // Refused for what it is: sending it again would be refused again.
    const bool refused = status >= 400 && status < 500 && status != 429;
    if (taken)
        m_store.sent(file, body);
    else if (refused)
        Store::drop(file);
    // No answer, or "not now": it waits for another time.
    if (!taken && !refused) {
        rest();
        return;
    }
    QMetaObject::invokeMethod(this, &Courier::next, Qt::QueuedConnection);
}

void Reports::Courier::rest() {
    m_busy = false;
    emit idle();
}
