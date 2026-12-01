#include "hubai.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <utility>

#include "aiendpoint.h"
#include "airegistry.h"
#include "capabilitytest.h"
#include "gemini.h"
#include "hubairequest.h"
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

// The provider's key kept or forgotten as `choice` says, for these settings.
[[nodiscard]] std::expected<void, Failure> keepKey(const Settings &settings, const HubAiChoice &choice, SecretStore &secrets) {
    if (!choice.key && !choice.forgetKey)
        return {};
    const QString key = choice.key.value_or(QString());
    if (choice.provider == "gemini"_L1)
        return Gemini::keepKey(key, secrets);
    if (const auto kept = AiEndpoints::keepKey(AiEndpoints::baseUrl(settings), key, secrets); !kept)
        return std::unexpected(Failure::said(kept.error()));
    return {};
}

} // namespace

HubAi::HubAi(Parts parts) : m_parts(std::move(parts)) {}

HubAi::~HubAi() = default;

QString HubAi::changesFile() const { return QDir(m_parts.state).filePath(u"ai-changes.json"_s); }

QJsonArray HubAi::changes() const {
    QFile file(changesFile());
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).array() : QJsonArray();
}

std::expected<void, Failure> HubAi::record(const HubAiChoice &choice, const QString &computer) const {
    const Failure unrecorded(Code::HubAiUnrecorded, {changesFile()});
    QJsonArray recorded;
    // A record that is there and can't be read is not written over: what it held would be lost.
    if (QFile file(changesFile()); file.exists()) {
        const QJsonDocument held = file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()) : QJsonDocument();
        if (!held.isArray())
            return std::unexpected(unrecorded);
        recorded = held.array();
    }
    recorded.prepend(QJsonObject{{"at", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                                 {"computer", computer},
                                 {"provider", choice.provider},
                                 {"address", choice.address},
                                 {"model", choice.model},
                                 {"hosted", choice.hosted},
                                 {"key", keyWord(choice)}});
    while (recorded.size() > kept)
        recorded.removeLast();
    QSaveFile file(changesFile());
    if (!QDir().mkpath(m_parts.state) || !file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(recorded).toJson()) < 0
        || !file.commit())
        return std::unexpected(unrecorded);
    return {};
}

QJsonObject HubAi::tested() const {
    if (!m_test)
        return {};
    QJsonObject outcome = QJsonObject::fromVariantMap(m_test->outcome(Capability::Quick));
    // A server may say the key back to whoever used it: never on to a computer.
    const QString name = HubSettings::keyName(*m_tried);
    QStringList keys;
    if (const auto server = AiEndpoints::server(*m_tried); m_tried->aiProvider() == "openai"_L1 && server)
        keys << server->currentKey();
    if (!name.isEmpty())
        keys << m_parts.secrets.get().get(name) << AiEndpoints::keptKey(name, m_parts.secrets.get());
    if (m_tried->aiProvider() == "gemini"_L1)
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
    QJsonArray latest = changes();
    while (latest.size() > told)
        latest.removeLast();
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
            {"test", tested()}};
}

std::expected<QJsonObject, Failure> HubAi::set(const QJsonObject &asked) {
    const auto choice = HubAiRequest::read(asked);
    if (!choice)
        return std::unexpected(choice.error());
    const QString computer = asked.value("computer"_L1).toString(u"this hub"_s);
    // Hosted work on the hub's books is confirmed by the number of them: more than were told of ask again.
    std::optional<Waiting> waiting;
    if (choice->hosted) {
        const auto counted = m_parts.waiting();
        if (!counted)
            return std::unexpected(counted.error());
        if (!choice->confirmed || *choice->confirmed < counted->books)
            waiting = *counted;
    }
    QString to;
    const auto written = HubSettings::rewrite(m_parts.settings, *choice, [&](const Settings &settings) -> std::expected<bool, Failure> {
        // Asked first, and nothing touched, with the name of where it would go.
        if (waiting) {
            to = choice->provider == "gemini"_L1 ? u"Gemini"_s : AiEndpoints::name(settings);
            return false;
        }
        if (const auto recorded = record(*choice, computer); !recorded)
            return std::unexpected(recorded.error());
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
    m_parts.changed();
    qCInfo(lcHub).noquote() << computer << "set the hub's AI:" << choice->provider << choice->address << "model" << choice->model
                            << (choice->hosted ? "hosted allowed" : "hosted not allowed") << "key" << keyWord(*choice);
    QJsonObject answer = status();
    answer.insert("applied"_L1, true);
    return answer;
}

std::expected<QJsonObject, Failure> HubAi::test(const QJsonObject &asked) {
    for (const QString &field : asked.keys())
        if (field != "request"_L1 && field != "computer"_L1 && field != "hosted_once"_L1)
            return std::unexpected(Failure(Code::HubAiField, {u"?"_s}));
    const QJsonValue once = asked.value("hosted_once"_L1);
    if (!once.isUndefined() && !once.isBool())
        return std::unexpected(Failure(Code::HubAiField, {u"hosted_once"_s}));
    // One at a time: another asked meanwhile is told of the one under way.
    if (m_test && m_test->outcome(Capability::Quick).value(u"state"_s) == u"running"_s)
        return QJsonObject{{"test", tested()}};
    HubSettings::startLocal(m_parts.settings);
    m_test.reset();
    m_tried = std::make_unique<Settings>(m_parts.settings);
    if (m_tried->standingIn())
        return std::unexpected(m_tried->problem().isEmpty() ? Failure(Code::HubBadRequest) : Failure::said(m_tried->problem()));
    m_test = std::make_unique<CapabilityTest>(m_tried.get());
    qCInfo(lcHub).noquote() << asked.value("computer"_L1).toString(u"this hub"_s) << "tests the hub's AI"
                            << (once.toBool() ? "(allowed to be hosted this once)." : ".");
    m_test->run(Capability::Quick, once.toBool());
    return QJsonObject{{"test", tested()}};
}

void HubAi::addTo(HubRequests &requests) {
    requests.add(u"ai"_s, [this](const QJsonObject &, HubKeeper &) -> std::expected<QJsonObject, Failure> { return status(); });
    requests.add(u"ai-set"_s, [this](const QJsonObject &asked, HubKeeper &) { return set(asked); });
    requests.add(u"ai-test"_s, [this](const QJsonObject &asked, HubKeeper &) { return test(asked); });
}
