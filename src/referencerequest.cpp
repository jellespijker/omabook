#include "referencerequest.h"

#include <QEventLoop>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <chrono>
#include <memory>

using namespace Qt::StringLiterals;

namespace {

// How long an answer may stall before it is given up on.
constexpr std::chrono::milliseconds patience{std::chrono::seconds{15}};

// `path` with its one place filled in, at the work's host or the stand-in.
[[nodiscard]] QUrl at(const Reference::Declaration &work, QString path, QStringView place, const QString &value) {
    path.replace(place.toString(), QString::fromLatin1(QUrl::toPercentEncoding(value)));
    QUrl url(u"https://"_s + work.host + path, QUrl::StrictMode);
    const QUrl stand(qEnvironmentVariable("OMABOOK_REFERENCE_STANDIN"));
    if (stand.isValid() && (stand.host() == "127.0.0.1"_L1 || stand.host() == "localhost"_L1)) {
        url.setScheme(stand.scheme());
        url.setHost(stand.host());
        url.setPort(stand.port());
    }
    return url;
}

} // namespace

std::expected<QByteArray, Failure> ReferenceRequest::get(QNetworkAccessManager &network, const QUrl &url, const QString &who) {
    QNetworkRequest request(url);
    // Wikimedia asks clients to say who they are and where to read about them:
    // the app, its version and the project's page, and nothing of the person.
    request.setHeader(QNetworkRequest::UserAgentHeader, "Omabook/" OMABOOK_VERSION " (https://github.com/jellespijker/omabook)");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(patience);
    const std::unique_ptr<QNetworkReply> reply(network.get(request));
    bool tooLong = false;
    QEventLoop loop;
    QObject::connect(reply.get(), &QNetworkReply::downloadProgress, &loop, [&](qint64 received) {
        if (received > mostBytes) {
            tooLong = true;
            reply->abort();
        }
    });
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished())
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 429)
        return std::unexpected(Failure(Failure::Code::CatalogTurnsAway, {who}));
    if (tooLong)
        return std::unexpected(Failure(Failure::Code::CatalogAnswerStrange, {who}));
    if (reply->error() != QNetworkReply::NoError || status != 200)
        return std::unexpected(Failure(Failure::Code::CatalogUnreachable,
                                       {who, reply->error() != QNetworkReply::NoError ? reply->errorString() : QString::number(status)}));
    return reply->read(mostBytes);
}

QUrl ReferenceRequest::search(const Reference::Declaration &work, const QString &name) { return at(work, work.search, u"{name}", name); }

QUrl ReferenceRequest::page(const Reference::Declaration &work, const QString &id) { return at(work, work.page, u"{id}", id); }
