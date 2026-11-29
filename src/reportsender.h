#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QUrl>
#include <functional>
#include <memory>
#include <utility>

#include "reportconfig.h"
#include "reportrun.h"
#include "reportstore.h"

// What carries the reports and runs that wait to where they go, one at a time.
namespace Reports {

struct Request {
    QUrl url;
    QList<std::pair<QByteArray, QByteArray>> headers;
    QByteArray body;
};

// How a request leaves the computer: over the network, or in a test into the
// test's hands.
class Transport {
public:
    Transport() = default;
    Transport(const Transport &) = delete;
    Transport &operator=(const Transport &) = delete;
    Transport(Transport &&) = delete;
    Transport &operator=(Transport &&) = delete;
    virtual ~Transport() = default;
    // `done` is told the answer's status, 0 where there was none.
    virtual void post(const Request &request, std::function<void(int status)> done) = 0;
};

// Over HTTPS, following no redirect: a report goes where its address says, or nowhere.
[[nodiscard]] std::unique_ptr<Transport> networkTransport();

class Courier : public QObject {
    Q_OBJECT

public:
    // `allowed` is asked before each report: a no said meanwhile is a no.
    // The runs sent are this process's own (reportrun.h).
    Courier(Store store, Address address, std::unique_ptr<Transport> transport, std::function<bool()> allowed, QObject *parent = nullptr);
    // Sends what waits, the oldest first, unless it is at it already.
    void send();
    [[nodiscard]] bool busy() const noexcept { return m_busy; }

signals:
    // Nothing more is sent for now: nothing waits, or it can't go.
    void idle();

private:
    void next();
    // False where nothing of a run is to be sent.
    bool nextRun();
    void post(const QByteArray &body, std::function<void(int status)> done);
    void answered(const QString &file, const QByteArray &body, int status);
    void answeredRun(const Runs::Waiting &waiting, int status);
    void rest();

    Store m_store;
    Runs m_runs;
    Address m_address;
    std::unique_ptr<Transport> m_transport;
    std::function<bool()> m_allowed;
    bool m_busy = false;
};

} // namespace Reports
