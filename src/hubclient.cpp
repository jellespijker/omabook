#include "hubclient.h"

#include <QElapsedTimer>
#include <QThread>

using namespace Qt::StringLiterals;

std::expected<QJsonObject, Failure> HubClient::asked(const QString &host, const Ask &ask, const QJsonObject &request) {
    auto answer = ask(request);
    // A hub from before refuses the name, and was sent nothing more than that request.
    const QString unknown = Failure(Failure::Code::HubUnknownRequest, {request.value("request"_L1).toString()}).english();
    if (!answer && answer.error().english() == unknown)
        return std::unexpected(Failure(Failure::Code::HubTooOld, {host}));
    return answer;
}

std::expected<QJsonObject, Failure> HubClient::testAi(const QString &host, const Ask &ask, AiTest test, std::chrono::milliseconds every,
                                                      std::chrono::milliseconds longest) {
    // Asked of "ai" first, so that a hub from before is told as such.
    const auto stands = asked(host, ask, {{"request", "ai"}});
    if (!stands)
        return std::unexpected(stands.error());
    if (test.pictures && !stands->contains("pictures"_L1))
        return std::unexpected(Failure(Failure::Code::HubTooOld, {host}));
    QJsonObject request{{"request", "ai-test"}, {"hosted_once", test.hostedOnce}};
    if (test.pictures)
        request.insert("capability"_L1, u"pictures"_s);
    auto answer = asked(host, ask, request);
    QElapsedTimer waited;
    waited.start();
    while (answer && answer->value("test"_L1).toObject().value("state"_L1).toString() == "running"_L1
           && waited.durationElapsed() < longest) {
        QThread::sleep(every);
        answer = asked(host, ask, {{"request", "ai"}});
    }
    if (!answer)
        return std::unexpected(answer.error());
    return answer->value("test"_L1).toObject();
}
