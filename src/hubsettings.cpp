#include "hubsettings.h"

#include <QFile>
#include <QJsonObject>
#include <QScopeGuard>
#include <QUrl>

#include "aiendpoint.h"
#include "aiprivacy.h"
#include "gemini.h"
#include "jsonfile.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

// Without user name, password, query or fragment, as a computer is told it.
[[nodiscard]] QString told(const QString &address) {
    return QUrl(address).toString(QUrl::RemoveUserInfo | QUrl::RemoveQuery | QUrl::RemoveFragment);
}

[[nodiscard]] QString seeingUrl(const Settings &settings) {
    return AiEndpoints::apiUrl(AiPrivacy::chosen(settings, Capability::Pictures).value("url"_L1).toString().trimmed());
}

// Seeing pictures set as `choice` says, in its own capability; what else is kept there stays.
void chooseSeeing(Settings &settings, const HubAiChoice &choice) {
    QJsonObject capabilities = settings.capabilities();
    QJsonObject one = capabilities.value(Capabilities::name(Capability::Pictures)).toObject();
    for (const QString &field : {u"provider"_s, u"url"_s, u"model"_s})
        one.remove(field);
    one.insert("hosted"_L1, choice.hosted);
    if (choice.provider == "gemini"_L1)
        one.insert("provider"_L1, choice.provider);
    if (!choice.address.isEmpty())
        one.insert("url"_L1, choice.address);
    if (choice.provider != "gemini"_L1 && !choice.model.isEmpty())
        one.insert("model"_L1, choice.model);
    capabilities.insert(Capabilities::name(Capability::Pictures), one);
    settings.setCapabilities(capabilities);
    if (choice.provider == "gemini"_L1)
        Gemini::chooseModel(settings, Capability::Pictures, choice.model);
}

} // namespace

void HubSettings::startLocal(const QString &file) {
    // Never carried over from the older keys, which would allow hosted answers.
    if (Settings settings(file); !settings.hasCapabilities())
        settings.setCapabilities(Capabilities::fresh());
}

QString HubSettings::provider(const Settings &settings) {
    QString ai = settings.aiProvider();
    if (ai == "off"_L1 || ai == "gemini"_L1)
        return ai;
    if (ai != "openai"_L1)
        return u"other"_s;
    const QString preset = AiEndpoints::preset(settings);
    return HubAiRequest::providers().contains(preset) ? preset : u"other"_s;
}

QString HubSettings::address(const Settings &settings) {
    if (settings.aiProvider() != "openai"_L1)
        return {};
    return told(AiEndpoints::baseUrl(settings));
}

QString HubSettings::model(const Settings &settings) {
    if (settings.aiProvider() == "gemini"_L1)
        return Gemini::modelChosen(settings, Capability::Quick);
    return settings.aiProvider() == "openai"_L1 ? settings.aiModelFor(AiEndpoints::modelsKey(settings), u"quick"_s) : QString();
}

QString HubSettings::keyName(const Settings &settings) {
    if (settings.aiProvider() == "gemini"_L1)
        return u"gemini"_s;
    return settings.aiProvider() == "openai"_L1 ? AiEndpoints::baseUrl(settings) : QString();
}

QString HubSettings::seeingProvider(const Settings &settings) {
    if (AiPrivacy::chosen(settings, Capability::Pictures).value("provider"_L1).toString() == "gemini"_L1)
        return u"gemini"_s;
    return seeingUrl(settings).isEmpty() ? u"ai-server"_s : u"custom"_s;
}

QString HubSettings::seeingAddress(const Settings &settings) {
    const QString url = seeingUrl(settings);
    return seeingProvider(settings) == "custom"_L1 ? told(url) : QString();
}

QString HubSettings::seeingModel(const Settings &settings) {
    if (seeingProvider(settings) == "gemini"_L1)
        return Gemini::modelChosen(settings, Capability::Pictures);
    return AiPrivacy::chosen(settings, Capability::Pictures).value("model"_L1).toString().trimmed();
}

QString HubSettings::seeingKeyName(const Settings &settings) {
    const QString provider = seeingProvider(settings);
    if (provider == "gemini"_L1)
        return u"gemini"_s;
    return provider == "custom"_L1 ? seeingUrl(settings) : keyName(settings);
}

void HubSettings::choose(Settings &settings, const HubAiChoice &choice) {
    if (choice.capability == Capability::Pictures) {
        chooseSeeing(settings, choice);
        return;
    }
    if (choice.provider == "off"_L1 || choice.provider == "gemini"_L1) {
        settings.chooseAiProvider(choice.provider);
    } else {
        settings.chooseAiProvider(u"openai"_s);
        QJsonObject endpoint{{"preset", choice.provider}};
        if (!choice.address.isEmpty())
            endpoint.insert("base_url"_L1, choice.address);
        settings.setAiEndpoint(endpoint);
    }
    // The graph's passages are quick work and its comparing may not be: one model, and one say on hosted, for both.
    if (choice.provider == "gemini"_L1) {
        Gemini::chooseModel(settings, Capability::Answers, choice.model);
        Gemini::chooseModel(settings, Capability::Quick, choice.model);
    } else if (choice.provider != "off"_L1) {
        for (const QString &tier : {u"main"_s, u"quick"_s})
            settings.setAiModelFor(AiEndpoints::modelsKey(settings), tier, choice.model);
    }
    QJsonObject capabilities = settings.capabilities();
    for (const Capability capability : {Capability::Answers, Capability::Quick}) {
        QJsonObject one = capabilities.value(Capabilities::name(capability)).toObject();
        one.insert("hosted"_L1, choice.hosted);
        capabilities.insert(Capabilities::name(capability), one);
    }
    settings.setCapabilities(capabilities);
}

std::expected<bool, Failure> HubSettings::rewrite(const QString &file, const HubAiChoice &choice,
                                                  const std::function<std::expected<bool, Failure>(const Settings &)> &ready) {
    startLocal(file);
    const auto held = JsonFile::object(file);
    if (!held)
        return std::unexpected(held.error());
    const QString candidate = file + u".new"_s;
    QFile::remove(candidate);
    const auto cleared = qScopeGuard([&candidate] { QFile::remove(candidate); });
    if (const auto written = JsonFile::write(candidate, *held); !written)
        return std::unexpected(written.error());
    Settings settings(candidate);
    choose(settings, choice);
    const auto goOn = ready(settings);
    if (!goOn || !*goOn)
        return goOn;
    const auto made = JsonFile::object(candidate);
    if (!made)
        return std::unexpected(made.error());
    if (const auto written = JsonFile::write(file, *made); !written)
        return std::unexpected(written.error());
    return true;
}
