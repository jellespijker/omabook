#include "hubairequest.h"

#include <QHostAddress>
#include <QJsonValue>
#include <QRegularExpression>
#include <QUrl>
#include <algorithm>
#include <array>

#include "aiendpoint.h"

using namespace Qt::StringLiterals;
using Code = Failure::Code;

namespace {

constexpr qsizetype longestAddress = 512;

[[nodiscard]] std::unexpected<Failure> refused(const QString &field) { return std::unexpected(Failure(Code::HubAiField, {field})); }

// The field's text, when it is there: a string of that shape, or a refusal naming the field.
[[nodiscard]] std::expected<std::optional<QString>, Failure> text(const QJsonObject &asked, const QString &field,
                                                                  const QRegularExpression &shape) {
    const QJsonValue value = asked.value(field);
    if (value.isUndefined())
        return std::nullopt;
    if (!value.isString() || !shape.match(value.toString()).hasMatch())
        return refused(field);
    return value.toString();
}

[[nodiscard]] std::expected<bool, Failure> flag(const QJsonObject &asked, const QString &field) {
    const QJsonValue value = asked.value(field);
    if (!value.isUndefined() && !value.isBool())
        return refused(field);
    return value.toBool();
}

[[nodiscard]] std::expected<std::optional<qint64>, Failure> confirmedBooks(const QJsonObject &asked) {
    const QJsonValue value = asked.value("confirm"_L1);
    if (value.isUndefined())
        return std::nullopt;
    const QJsonObject confirm = value.toObject();
    const qint64 books = confirm.value("books"_L1).toInteger(-1);
    if (!value.isObject() || confirm.size() != 1 || books < 0)
        return refused(u"confirm"_s);
    return books;
}

// A link-local address is where a cloud keeps a machine's own credentials, and no AI server.
[[nodiscard]] bool machinesOwn(const QString &name) {
    QHostAddress host;
    if (!host.setAddress(name))
        return name.startsWith("metadata."_L1) || name == "metadata"_L1;
    bool four = false;
    const quint32 mapped = host.toIPv4Address(&four);
    return host.isLinkLocal() || (four && QHostAddress(mapped).isLinkLocal());
}

// Whether this is where an AI server may be: http or https, a host, and nothing beside its path.
[[nodiscard]] bool aServers(const QUrl &url) {
    const bool web = url.isValid() && (url.scheme() == "http"_L1 || url.scheme() == "https"_L1);
    const bool plain = url.userInfo().isEmpty() && !url.hasQuery() && !url.hasFragment();
    return web && plain && !url.host().isEmpty() && !machinesOwn(url.host());
}

// Which fields go together for seeing pictures: a key only where the address
// is the person's to say or Gemini's, and no count of books, none of which go.
[[nodiscard]] std::expected<void, Failure> fittingSeeing(const HubAiChoice &choice) {
    const bool server = choice.provider == "ai-server"_L1;
    if (choice.confirmed)
        return refused(u"confirm"_s);
    if ((choice.provider == "custom"_L1) == choice.address.isEmpty())
        return refused(u"address"_s);
    if (server && choice.key)
        return refused(u"key"_s);
    if (choice.forgetKey && (server || choice.key))
        return refused(u"forget_key"_s);
    return {};
}

// Which fields go together for the quick model.
[[nodiscard]] std::expected<void, Failure> fittingQuick(const HubAiChoice &choice) {
    const bool off = choice.provider == "off"_L1;
    const bool addressed = choice.provider == "ollama"_L1 || choice.provider == "custom"_L1;
    // Only where the address is the person's to say: OpenAI's key, which may come
    // from the hub's environment, goes to OpenAI and nowhere a computer names.
    if ((!addressed && !choice.address.isEmpty()) || (choice.provider == "custom"_L1 && choice.address.isEmpty()))
        return refused(u"address"_s);
    if (off && !choice.model.isEmpty())
        return refused(u"model"_s);
    if (off && choice.hosted)
        return refused(u"hosted"_s);
    if (off && choice.key)
        return refused(u"key"_s);
    if (choice.forgetKey && (off || choice.key))
        return refused(u"forget_key"_s);
    return {};
}

// Which fields go together.
[[nodiscard]] std::expected<void, Failure> fitting(const HubAiChoice &choice) {
    return choice.capability == Capability::Pictures ? fittingSeeing(choice) : fittingQuick(choice);
}

} // namespace

const QStringList &HubAiRequest::providers(Capability capability) {
    static const QStringList quick{u"off"_s, u"ollama"_s, u"openai"_s, u"custom"_s, u"gemini"_s};
    static const QStringList seeing{u"ai-server"_s, u"custom"_s, u"gemini"_s};
    return capability == Capability::Pictures ? seeing : quick;
}

std::expected<QString, Failure> HubAiRequest::address(const QString &typed) {
    static const QRegularExpression printable(u"^[\\x21-\\x7e]+$"_s);
    if (typed.size() > longestAddress || !printable.match(typed).hasMatch())
        return std::unexpected(Failure(Code::HubAiAddress));
    QString written = AiEndpoints::apiUrl(typed);
    if (!aServers(QUrl(written, QUrl::StrictMode)))
        return std::unexpected(Failure(Code::HubAiAddress));
    return written;
}

std::expected<HubAiChoice, Failure> HubAiRequest::read(const QJsonObject &asked) {
    static const QStringList fields{u"address"_s, u"capability"_s, u"computer"_s, u"confirm"_s,  u"forget_key"_s,
                                    u"hosted"_s,  u"key"_s,        u"model"_s,    u"provider"_s, u"request"_s};
    if (std::ranges::any_of(asked.keys(), [](const QString &field) { return !fields.contains(field); }))
        return refused(u"?"_s);
    // The hub's work asks its quick model, and a phone's photos its model that sees pictures.
    const auto capability = Capabilities::named(asked.value("capability"_L1).toString());
    if (capability != Capability::Quick && capability != Capability::Pictures)
        return refused(u"capability"_s);
    HubAiChoice choice{.capability = *capability,
                       .provider = asked.value("provider"_L1).toString(),
                       .address = {},
                       .model = {},
                       .key = {},
                       .confirmed = {}};
    if (!providers(choice.capability).contains(choice.provider))
        return refused(u"provider"_s);
    if (!asked.value("hosted"_L1).isBool())
        return refused(u"hosted"_s);
    choice.hosted = asked.value("hosted"_L1).toBool();

    static const QRegularExpression anything(u"^.*$"_s);
    static const QRegularExpression model(u"^[A-Za-z0-9._:/@+-]{0,200}$"_s);
    // What goes in a request's header: one word of printable ASCII.
    static const QRegularExpression key(u"^[\\x21-\\x7e]{1,1024}$"_s);
    const auto typed = text(asked, u"address"_s, anything);
    const auto named = text(asked, u"model"_s, model);
    const auto given = text(asked, u"key"_s, key);
    for (const auto *read : {&typed, &named, &given})
        if (!*read)
            return std::unexpected(read->error());
    if (const QString where = typed->value_or(QString()); !where.isEmpty()) {
        const auto taken = address(where);
        if (!taken)
            return std::unexpected(taken.error());
        choice.address = *taken;
    }
    choice.model = named->value_or(QString());
    choice.key = *given;
    const auto forget = flag(asked, u"forget_key"_s);
    if (!forget)
        return std::unexpected(forget.error());
    choice.forgetKey = *forget;
    const auto confirmed = confirmedBooks(asked);
    if (!confirmed)
        return std::unexpected(confirmed.error());
    choice.confirmed = *confirmed;
    if (const auto fits = fitting(choice); !fits)
        return std::unexpected(fits.error());
    return choice;
}
