#include "seeing.h"

#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <optional>
#include <utility>

#include "ai.h"
#include "aifailures.h"
#include "aifallback.h"
#include "gemini.h"
#include "openaiprovider.h"
#include "picturerequest.h"
#include "secretstore.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

using Code = Failure::Code;

// Why `where` may not be shown a picture, when it is someone else's computer.
[[nodiscard]] std::optional<Failure> refusal(const Settings &settings, bool hosted, const QString &where, AiPrivacy::HostedAsked asked) {
    switch (AiPrivacy::refusal(settings, Capability::Pictures, hosted, asked)) {
    case CapabilityLack::None:
        return std::nullopt;
    case CapabilityLack::HostedNotChosen:
        return Failure(Code::HostedNotChosen, {where});
    default:
        return Failure(Code::SeeingHosted, {where});
    }
}

// Gemini, where it is chosen for seeing pictures (#145): always someone else's computer.
[[nodiscard]] std::expected<Seeing::Route, Failure> geminiRoute(const Settings &settings, AiPrivacy::HostedAsked asked) {
    if (auto refused = refusal(settings, true, u"Gemini"_s, asked))
        return std::unexpected(*std::move(refused));
    const auto api = Gemini::api(settings);
    if (!api)
        return std::unexpected(api.error());
    return Seeing::Route{
        .server = {.preset = u"gemini"_s, .name = u"Gemini"_s, .baseUrl = api->baseUrl, .key = api->key, .keyFile = {}, .model = {}},
        .model = Gemini::modelFor(settings, Capability::Pictures),
        .hosted = true,
        .gemini = true,
        .insteadOf = {}};
}

// The server pictures are sent to and the model asked: one named for them
// alone, with its model or none yet, else the AI server with the model named
// for them, else its main model.
[[nodiscard]] std::expected<Seeing::Route, Failure> serverRoute(const Settings &settings, const QJsonObject &chosen) {
    QString model = chosen.value("model"_L1).toString().trimmed();
    if (const QString url = AiEndpoints::apiUrl(chosen.value("url"_L1).toString()); !url.isEmpty())
        return Seeing::Route{.server = {.preset = u"custom"_s,
                                        .name = QUrl(url).host(),
                                        .baseUrl = url,
                                        .key = AiEndpoints::keptKey(url, Secrets::shared()),
                                        .keyFile = {},
                                        .model = {}},
                             .model = model,
                             .hosted = false,
                             .gemini = false,
                             .insteadOf = {}};
    if (model.isEmpty())
        model = Ai::models(settings, AiEndpoints::modelsKey(settings)).main;
    auto server = AiEndpoints::server(settings, model);
    if (!server)
        return std::unexpected(Failure(Code::SeeingNoServer, {server.error()}));
    if (model.isEmpty())
        model = server->model;
    return Seeing::Route{.server = *std::move(server), .model = model, .hosted = false, .gemini = false, .insteadOf = {}};
}

// What a request came to, once it ended.
struct Answered {
    int status = 0;
    QNetworkReply::NetworkError error = QNetworkReply::NoError;
    QString errorString;
    QJsonObject body;
};

// On a thread of its own, or the command line's, which has nothing else to do meanwhile.
[[nodiscard]] Answered posted(const QNetworkRequest &request, const QByteArray &body) {
    QNetworkAccessManager network;
    QNetworkReply *reply = network.post(request, body);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    reply->deleteLater();
    return {.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
            .error = reply->error(),
            .errorString = reply->errorString(),
            .body = QJsonDocument::fromJson(reply->readAll()).object()};
}

[[nodiscard]] std::expected<QString, Failure> askGemini(const Seeing::Route &route, const Seeing::Picture &picture, const QString &prompt,
                                                        std::chrono::milliseconds timeout) {
    const Gemini::Api api{.baseUrl = route.server.baseUrl, .key = route.server.key};
    const Answered answered =
        posted(Gemini::request(api, route.model, u":generateContent", timeout),
               QJsonDocument(Gemini::pictureBody(prompt, picture.bytes, picture.mimeType)).toJson(QJsonDocument::Compact));
    if (answered.status != 200 && Gemini::keyRefused(answered.status, answered.body))
        return std::unexpected(Failure(Code::GeminiRefusedKey));
    if (answered.status != 200)
        return std::unexpected(AiFailures::ofServer({.where = api.host(),
                                                     .status = answered.status,
                                                     .error = answered.error,
                                                     .errorString = answered.errorString,
                                                     .said = AiFailures::serverSaid(answered.body),
                                                     .model = route.model,
                                                     .keySet = true}));
    if (Gemini::declined(answered.body))
        return std::unexpected(Failure(Code::AiDeclined));
    return Gemini::textOf(answered.body).trimmed();
}

// A server that has the model and can't show it a picture says so in its own
// words, of the image or of vision; one without the model is said as that.
[[nodiscard]] Failure failureOf(const AiFailures::Reply &reply) {
    const Failure failure = AiFailures::ofServer(reply);
    const QString &said = reply.said.message;
    const bool ofSeeing = said.contains("image"_L1, Qt::CaseInsensitive) || said.contains("vision"_L1, Qt::CaseInsensitive);
    return failure.code() == Code::AiAnswered && ofSeeing ? Failure(Code::SeeingNoVision, {reply.model, reply.where}) : failure;
}

} // namespace

std::expected<Seeing::Route, Failure> Seeing::route(const Settings &settings, AiPrivacy::HostedAsked asked) {
    // A server of the person's own is a model too: Off shows nothing to it.
    if (settings.aiOff())
        return std::unexpected(Failure(Code::AiOff));
    const QJsonObject chosen = AiPrivacy::chosen(settings, Capability::Pictures);
    if (chosen.value("provider"_L1).toString() == "gemini"_L1)
        return geminiRoute(settings, asked);
    auto found = serverRoute(settings, chosen);
    if (!found)
        return found;
    found->hosted = AiPrivacy::hosted(settings, found->server.baseUrl, found->model);
    const QString where = AiEndpoints::runsElsewhere(found->model) ? found->model : found->server.host();
    if (auto refused = refusal(settings, found->hosted, where, asked))
        return std::unexpected(*std::move(refused));
    // The first away: the fallback chosen for it, by the same rule.
    if (auto instead = AiFallback::instead(settings, Capability::Pictures, found->server.baseUrl, found->model, asked))
        return Route{.server = std::move(instead->server),
                     .model = instead->model,
                     .hosted = instead->hosted,
                     .gemini = false,
                     .insteadOf = instead->first};
    return found;
}

std::expected<QString, Failure> Seeing::ask(const Route &route, const Picture &picture, const QString &prompt,
                                            std::chrono::milliseconds timeout) {
    if (picture.bytes.isEmpty())
        return std::unexpected(Failure(Code::SeeingNoPicture));
    if (route.gemini)
        return askGemini(route, picture, prompt, timeout);
    QString model = route.model;
    if (model.isEmpty()) {
        // A server of its own with no model named: the first it lists that runs on it.
        const auto listed = OpenAiProvider::listModels(route.server);
        if (!listed)
            return std::unexpected(listed.error());
        const auto first = OpenAiProvider::defaultModel(route.server, *listed);
        if (!first)
            return std::unexpected(first.error());
        model = *first;
    }
    const Answered answered =
        posted(PictureRequest::chat(route.server, timeout), PictureRequest::body(model, prompt, picture.bytes, picture.mimeType));
    if (answered.status != 200 || answered.error != QNetworkReply::NoError)
        return std::unexpected(failureOf({.where = route.server.host(),
                                          .status = answered.status,
                                          .error = answered.error,
                                          .errorString = answered.errorString,
                                          .said = AiFailures::serverSaid(answered.body),
                                          .model = model,
                                          .keySet = !route.server.currentKey().isEmpty()}));
    return PictureRequest::textOf(answered.body);
}
