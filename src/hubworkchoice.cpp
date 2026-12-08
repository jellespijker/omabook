#include "hubworkchoice.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <algorithm>
#include <limits>

#include "airegistry.h"
#include "hubrequests.h"
#include "log.h"
#include "settings.h"

using namespace Qt::StringLiterals;
using Code = Failure::Code;

namespace {

// How many of the changes the status tells of.
constexpr qsizetype told = 5;

[[nodiscard]] QStringList namesOf(const QJsonArray &array) {
    QStringList names;
    for (const auto &name : array)
        names << name.toString();
    return names;
}

[[nodiscard]] bool isCount(const QJsonValue &value, qint64 most) {
    return value.isDouble() && value.toDouble() == static_cast<double>(value.toInteger(-1)) && value.toInteger(-1) >= 0
           && value.toInteger(-1) <= most;
}

// The fields a change may hold, each checked by what it is.
[[nodiscard]] std::expected<void, Failure> typed(const QJsonObject &asked) {
    for (const QString &field : asked.keys()) {
        const QJsonValue value = asked.value(field);
        const bool fits = (field == "request"_L1 || field == "computer"_L1) || (field == "on"_L1 && value.isBool())
                          || (field == "libraries"_L1 && value.isArray()
                              && std::ranges::all_of(value.toArray(), [](const QJsonValue &name) { return name.isString(); }))
                          || (field == "pause_hours"_L1 && isCount(value, HubWorkChoices::longestPause))
                          || (field == "confirm"_L1 && isCount(value.toObject().value("books"_L1), std::numeric_limits<qint32>::max()));
        if (!fits)
            return std::unexpected(Failure(Code::HubSetField, {field.left(32)}));
    }
    return {};
}

} // namespace

QJsonObject HubWorkChoice::toJson(const QDateTime &now) const {
    QJsonObject json{{"on", on}, {"libraries", QJsonArray::fromStringList(libraries)}};
    if (pausedUntil.isValid() && pausedUntil > now)
        json.insert("paused_until"_L1, pausedUntil.toUTC().toString(Qt::ISODate));
    return json;
}

HubWorkChoices::HubWorkChoices(Parts parts)
    : m_parts(std::move(parts)), m_file(QDir(m_parts.state).filePath(u"work-choice.json"_s)),
      m_changes(QDir(m_parts.state).filePath(u"work-changes.json"_s)) {}

HubWorkChoice HubWorkChoices::current() const {
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject held = QJsonDocument::fromJson(file.readAll()).object();
    return {.on = held.value("on"_L1).toBool(true),
            .libraries = namesOf(held.value("libraries"_L1).toArray()),
            .pausedUntil = QDateTime::fromString(held.value("paused_until"_L1).toString(), Qt::ISODate)};
}

QJsonObject HubWorkChoices::status() const {
    QJsonObject status = current().toJson(QDateTime::currentDateTime());
    status.insert("changes"_L1, m_changes.latest(told));
    return status;
}

std::expected<HubWorkChoice, Failure> HubWorkChoices::read(const QJsonObject &asked) const {
    if (const auto checked = typed(asked); !checked)
        return std::unexpected(checked.error());
    HubWorkChoice choice = current();
    if (asked.contains("on"_L1))
        choice.on = asked.value("on"_L1).toBool();
    if (asked.contains("libraries"_L1)) {
        const QStringList kept = m_parts.libraries();
        choice.libraries = namesOf(asked.value("libraries"_L1).toArray());
        choice.libraries.removeDuplicates();
        for (const QString &name : std::as_const(choice.libraries))
            if (!kept.contains(name))
                return std::unexpected(Failure(Code::HubNoSuchLibrary, {name.left(64)}));
        choice.libraries.sort();
    }
    if (asked.contains("pause_hours"_L1)) {
        const qint64 hours = asked.value("pause_hours"_L1).toInteger();
        choice.pausedUntil = hours == 0 ? QDateTime() : QDateTime::currentDateTimeUtc().addSecs(hours * 3600);
    }
    return choice;
}

std::expected<void, Failure> HubWorkChoices::write(const HubWorkChoice &choice) const {
    QJsonObject held{{"on", choice.on}, {"libraries", QJsonArray::fromStringList(choice.libraries)}};
    if (choice.pausedUntil.isValid())
        held.insert("paused_until"_L1, choice.pausedUntil.toUTC().toString(Qt::ISODate));
    QSaveFile file(m_file);
    if (!QDir().mkpath(m_parts.state) || !file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(held).toJson()) < 0 || !file.commit())
        return std::unexpected(Failure(Code::HubChangeUnrecorded, {m_file}));
    return {};
}

std::expected<QJsonObject, Failure> HubWorkChoices::toConfirm(const HubWorkChoice &choice, qint64 confirmed) const {
    const QDateTime now = QDateTime::currentDateTime();
    const Settings settings(m_parts.settings);
    const CapabilityStatus quick = AiRegistry::status(settings, Capability::Quick);
    // Hosted where it is allowed to be and isn't known to be the person's own: asked, as the AI's change is (HubAi).
    const bool hosted = quick.available ? quick.hosted : settings.capability(Capability::Quick).value("hosted"_L1).toBool();
    if (!hosted || !choice.runs(now))
        return QJsonObject();
    const auto after = m_parts.waiting(choice);
    if (!after)
        return std::unexpected(after.error());
    // As many books as already went that way ask for no yes again: only more.
    const HubWorkChoice before = current();
    qint64 already = 0;
    if (before.runs(now)) {
        const auto was = m_parts.waiting(before);
        if (!was)
            return std::unexpected(was.error());
        already = was->books;
    }
    if (after->books <= already || confirmed >= after->books)
        return QJsonObject();
    return QJsonObject{{"books", after->books}, {"requests", after->requests}, {"characters", after->characters}, {"to", quick.provider}};
}

std::expected<QJsonObject, Failure> HubWorkChoices::set(const QJsonObject &asked) {
    const auto choice = read(asked);
    if (!choice)
        return std::unexpected(choice.error());
    const auto confirm = toConfirm(*choice, asked.value("confirm"_L1).toObject().value("books"_L1).toInteger(-1));
    if (!confirm)
        return std::unexpected(confirm.error());
    if (!confirm->isEmpty())
        return QJsonObject{{"applied", false}, {"confirm", *confirm}};
    const QString computer = asked.value("computer"_L1).toString(u"this hub"_s);
    if (const auto recorded = m_changes.record(computer, choice->toJson(QDateTime::currentDateTime())); !recorded)
        return std::unexpected(recorded.error());
    if (const auto written = write(*choice); !written)
        return std::unexpected(written.error());
    qCInfo(lcHub).noquote() << computer << "chose the hub's background work:" << (choice->on ? "on" : "off") << "for"
                            << (choice->libraries.isEmpty() ? u"every library"_s : choice->libraries.join(u", "_s))
                            << (choice->runs(QDateTime::currentDateTime()) ? "" : "paused or off");
    m_parts.changed();
    QJsonObject answer = status();
    answer.insert("applied"_L1, true);
    return answer;
}

void HubWorkChoices::addTo(HubRequests &requests) {
    requests.add(u"work-set"_s, [this](const QJsonObject &asked, HubKeeper &) { return set(asked); });
}
