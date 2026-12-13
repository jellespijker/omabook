#include "hubai.h"

#include <QDir>
#include <utility>

#include "aiendpoint.h"
#include "airegistry.h"
#include "capabilitytest.h"
#include "gemini.h"
#include "hubairequest.h"
#include "hubchanges.h"
#include "hubrequests.h"
#include "hubsettings.h"
#include "log.h"
#include "secretstore.h"
#include "settings.h"

using namespace Qt::StringLiterals;
using Code = Failure::Code;

namespace {

// How much of what a server said a computer is told.
constexpr qsizetype longestSaid = 300;
// How many of the changes the status tells of.
constexpr qsizetype told = 5;

[[nodiscard]] bool fromEnvironment(const Settings &settings, const SecretStore &secrets) {
    if (settings.aiProvider() == "gemini"_L1)
        return secrets.get(u"gemini"_s).isEmpty() && !qEnvironmentVariableIsEmpty(Gemini::keyVariable);
    const AiEndpoint *row = settings.aiProvider() == "openai"_L1 ? AiEndpoints::find(AiEndpoints::preset(settings)) : nullptr;
    return row != nullptr && *row->keyVariable != '\0' && !qEnvironmentVariableIsEmpty(row->keyVariable);
}

[[nodiscard]] bool hasKey(const Settings &settings) {
    if (settings.aiProvider() == "gemini"_L1)
        return Gemini::hasKey();
    return settings.aiProvider() == "openai"_L1 && AiEndpoints::hasKey(settings);
}

[[nodiscard]] QString keyWord(const HubAiChoice &choice) {
    if (choice.key)
        return u"set"_s;
    return choice.forgetKey ? u"forgotten"_s : u"kept"_s;
}

// The provider's key kept or forgotten as `choice` says, for these settings:
// under the quick model's server, or the address given for seeing pictures.
[[nodiscard]] std::expected<void, Failure> keepKey(const Settings &settings, const HubAiChoice &choice, SecretStore &secrets) {
    if (!choice.key && !choice.forgetKey)
        return {};
    const QString key = choice.key.value_or(QString());
    if (choice.provider == "gemini"_L1)
        return Gemini::keepKey(key, secrets);
    const QString where = choice.capability == Capability::Pictures ? choice.address : AiEndpoints::baseUrl(settings);
    if (const auto kept = AiEndpoints::keepKey(where, key, secrets); !kept)
        return std::unexpected(Failure::said(kept.error()));
    return {};
}

// How the model that sees pictures stands (#457), as "ai" says the quick one's.
[[nodiscard]] QJsonObject seeing(const Settings &settings, const SecretStore &secrets) {
    const QString provider = HubSettings::seeingProvider(settings);
    const QString address = HubSettings::seeingAddress(settings);
    bool key = false;
    bool environment = false;
    if (provider == "gemini"_L1) {
        key = Gemini::hasKey();
        environment = secrets.get(u"gemini"_s).isEmpty() && !qEnvironmentVariableIsEmpty(Gemini::keyVariable);
    } else if (provider == "custom"_L1) {
        key = !AiEndpoints::keptKey(HubSettings::seeingKeyName(settings), secrets).isEmpty();
    } else {
        key = hasKey(settings);
        environment = fromEnvironment(settings, secrets);
    }
    return {{"provider", provider},
            {"address", address},
            {"model", HubSettings::seeingModel(settings)},
            {"hosted", settings.capability(Capability::Pictures).value("hosted"_L1).toBool()},
            {"key", key},
            {"key_from_environment", environment},
            {"in_clear", !address.isEmpty() && AiEndpoints::inTheClear(address)},
            {"providers", QJsonArray::fromStringList(HubAiRequest::providers(Capability::Pictures))},
            {"usable", AiRegistry::status(settings, Capability::Pictures).toJson()}};
}

// What a Test asks for: the capability it tests, the quick model unless said
// (the model that sees pictures is tested with one, #457); nothing else but
// whether it may go to someone else's computer this once.
[[nodiscard]] std::expected<Capability, Failure> testOf(const QJsonObject &asked) {
    for (const QString &field : asked.keys())
        if (field != "request"_L1 && field != "computer"_L1 && field != "hosted_once"_L1 && field != "capability"_L1)
            return std::unexpected(Failure(Code::HubAiField, {u"?"_s}));
    const QJsonValue once = asked.value("hosted_once"_L1);
    if (!once.isUndefined() && !once.isBool())
        return std::unexpected(Failure(Code::HubAiField, {u"hosted_once"_s}));
    const QString named = asked.value("capability"_L1).toString(u"quick"_s);
    if (named != "quick"_L1 && named != "pictures"_L1)
        return std::unexpected(Failure(Code::HubAiField, {u"capability"_s}));
    return named == "pictures"_L1 ? Capability::Pictures : Capability::Quick;
}

} // namespace

HubAi::HubAi(Parts parts) : m_parts(std::move(parts)) {}

HubAi::~HubAi() = default;

HubChanges HubAi::changes() const { return HubChanges(QDir(m_parts.state).filePath(u"ai-changes.json"_s)); }

std::expected<void, Failure> HubAi::record(const HubAiChoice &choice, const QString &computer) const {
    return changes().record(computer, {{"capability", Capabilities::name(choice.capability)},
                                       {"provider", choice.provider},
                                       {"address", choice.address},
                                       {"model", choice.model},
                                       {"hosted", choice.hosted},
                                       {"key", keyWord(choice)}});
}

QJsonObject HubAi::tested() const {
    if (!m_test)
        return {};
    QJsonObject outcome = QJsonObject::fromVariantMap(m_test->outcome(m_testing));
    outcome.insert("capability"_L1, Capabilities::name(m_testing));
    // A server may say the key back to whoever used it: never on to a computer.
    QStringList keys;
    if (const auto server = AiEndpoints::server(*m_tried); m_tried->aiProvider() == "openai"_L1 && server)
        keys << server->currentKey();
    for (const QString &name : {HubSettings::keyName(*m_tried), HubSettings::seeingKeyName(*m_tried)})
        if (!name.isEmpty())
            keys << m_parts.secrets.get().get(name) << AiEndpoints::keptKey(name, m_parts.secrets.get());
    keys << qEnvironmentVariable(Gemini::keyVariable);
    for (const QString &field : {u"said"_s, u"message"_s}) {
        if (!outcome.contains(field))
            continue;
        QString said = outcome.value(field).toString();
        for (const QString &key : std::as_const(keys))
            if (!key.trimmed().isEmpty())
                said.replace(key.trimmed(), u"***"_s);
        outcome.insert(field, said.left(longestSaid));
    }
    return outcome;
}

QJsonObject HubAi::status() const {
    HubSettings::startLocal(m_parts.settings);
    const Settings settings(m_parts.settings);
    const QJsonArray latest = changes().latest(told);
    const QString address = HubSettings::address(settings);
    return {{"provider", HubSettings::provider(settings)},
            {"address", address},
            {"model", HubSettings::model(settings)},
            {"hosted", settings.capability(Capability::Quick).value("hosted"_L1).toBool()},
            {"key", hasKey(settings)},
            {"key_from_environment", fromEnvironment(settings, m_parts.secrets.get())},
            {"in_clear", !address.isEmpty() && AiEndpoints::inTheClear(address)},
            {"providers", QJsonArray::fromStringList(HubAiRequest::providers())},
            {"usable", AiRegistry::status(settings, Capability::Quick).toJson()},
            {"unreadable", settings.standingIn()},
            {"changes", latest},
            {"test", tested()},
            {"pictures", seeing(settings, m_parts.secrets.get())}};
}

std::expected<std::optional<HubAi::Waiting>, Failure> HubAi::unconfirmed(const HubAiChoice &choice) const {
    // Hosted work on the hub's books is confirmed by the number of them: more than were told of ask again.
    // Seeing pictures sends no book, so it asks for no count (#457).
    if (!choice.hosted || choice.capability != Capability::Quick)
        return std::nullopt;
    const auto counted = m_parts.waiting();
    if (!counted)
        return std::unexpected(counted.error());
    if (!choice.confirmed || *choice.confirmed < counted->books)
        return *counted;
    return std::nullopt;
}

std::expected<QJsonObject, Failure> HubAi::set(const QJsonObject &asked) {
    const auto choice = HubAiRequest::read(asked);
    if (!choice)
        return std::unexpected(choice.error());
    const QString computer = asked.value("computer"_L1).toString(u"this hub"_s);
    // Seeing pictures is no part of the hub's work on its books: that goes on as it went.
    const bool work = choice->capability == Capability::Quick;
    const auto pending = unconfirmed(*choice);
    if (!pending)
        return std::unexpected(pending.error());
    const std::optional<Waiting> &waiting = *pending;
    QString to;
    const auto written = HubSettings::rewrite(m_parts.settings, *choice, [&](const Settings &settings) -> std::expected<bool, Failure> {
        // Asked first, and nothing touched, with the name of where it would go.
        if (waiting) {
            to = choice->provider == "gemini"_L1 ? u"Gemini"_s : AiEndpoints::name(settings);
            return false;
        }
        if (const auto recorded = record(*choice, computer); !recorded)
            return std::unexpected(recorded.error());
        if (work)
            m_parts.changing();
        if (const auto kept = keepKey(settings, *choice, m_parts.secrets.get()); !kept)
            return std::unexpected(kept.error());
        return true;
    });
    if (!written)
        return std::unexpected(written.error());
    if (waiting)
        return QJsonObject{
            {"applied", false},
            {"confirm",
             QJsonObject{{"books", waiting->books}, {"requests", waiting->requests}, {"characters", waiting->characters}, {"to", to}}}};
    m_test.reset(); // what it came to was of the settings before
    if (work)
        m_parts.changed();
    qCInfo(lcHub).noquote() << computer << "set the hub's AI for" << Capabilities::name(choice->capability) + u':' << choice->provider
                            << choice->address << "model" << choice->model << (choice->hosted ? "hosted allowed" : "hosted not allowed")
                            << "key" << keyWord(*choice);
    QJsonObject answer = status();
    answer.insert("applied"_L1, true);
    return answer;
}

std::expected<QJsonObject, Failure> HubAi::test(const QJsonObject &asked) {
    const auto capability = testOf(asked);
    if (!capability)
        return std::unexpected(capability.error());
    const bool once = asked.value("hosted_once"_L1).toBool();
    // One at a time: another asked meanwhile is told of the one under way.
    if (m_test && m_test->outcome(m_testing).value(u"state"_s) == u"running"_s)
        return QJsonObject{{"test", tested()}};
    HubSettings::startLocal(m_parts.settings);
    m_test.reset();
    m_tried = std::make_unique<Settings>(m_parts.settings);
    if (m_tried->standingIn())
        return std::unexpected(m_tried->problem().isEmpty() ? Failure(Code::HubBadRequest) : Failure::said(m_tried->problem()));
    m_test = std::make_unique<CapabilityTest>(m_tried.get());
    m_testing = *capability;
    qCInfo(lcHub).noquote() << asked.value("computer"_L1).toString(u"this hub"_s) << "tests the hub's AI for"
                            << Capabilities::name(m_testing) << (once ? "(allowed to be hosted this once)." : ".");
    m_test->run(m_testing, once);
    return QJsonObject{{"test", tested()}};
}

void HubAi::addTo(HubRequests &requests) {
    requests.add(u"ai"_s, [this](const QJsonObject &, HubKeeper &) -> std::expected<QJsonObject, Failure> { return status(); });
    requests.add(u"ai-set"_s, [this](const QJsonObject &asked, HubKeeper &) { return set(asked); });
    requests.add(u"ai-test"_s, [this](const QJsonObject &asked, HubKeeper &) { return test(asked); });
}
