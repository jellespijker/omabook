#include "hubstreak.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <algorithm>
#include <array>
#include <utility>

#include "log.h"

using namespace Qt::StringLiterals;
using Code = Failure::Code;

namespace {

// What is wrong with the AI the hub asks, whatever the book sent: each with what to do about it.
struct OfTheHub {
    Code code;
    Code advice;
    bool mayBeTheBooks = false; // one book can bring it about too, by what it holds
};

constexpr auto ofTheHub = std::to_array<OfTheHub>({
    {Code::AiOff, Code::HubFixAi},
    {Code::AiUnreachable, Code::HubFixReach},
    {Code::AiQuickWaits, Code::HubFixReach},
    {Code::AiTimedOut, Code::HubFixReach, true},
    {Code::AiWantsKey, Code::HubFixKey},
    {Code::AiRefusedKey, Code::HubFixKey},
    {Code::AnthropicRefusedKey, Code::HubFixKey},
    {Code::GeminiNoKey, Code::HubFixKey},
    {Code::GeminiRefusedKey, Code::HubFixKey},
    {Code::AiNoModel, Code::HubFixModel},
    {Code::AiNoModelSaid, Code::HubFixModel},
    {Code::AiModelRefused, Code::HubFixModel},
    {Code::AiListsNoModels, Code::HubFixModel},
    {Code::AiLimited, Code::HubFixLimit},
    {Code::AiAnswered, Code::HubFixAi, true},
    {Code::AiError, Code::HubFixAi, true},
    {Code::AiNoCommand, Code::HubFixAi},
    {Code::AiPromptUnwritten, Code::HubFixDisk},
    {Code::AiStopped, Code::HubFixAi, true},
    {Code::AiProgramSaid, Code::HubFixAi, true},
    {Code::HubWorkUnfinished, Code::HubFixModel, true},
    {Code::HubWorkNoFolder, Code::HubFixDisk},
});

[[nodiscard]] const OfTheHub *found(Code code) {
    const auto *const row = std::ranges::find(ofTheHub, code, &OfTheHub::code);
    return row == ofTheHub.end() ? nullptr : row;
}

[[nodiscard]] QDateTime timeOf(const QJsonValue &value) { return QDateTime::fromString(value.toString(), Qt::ISODateWithMs); }

} // namespace

bool HubStreak::stopsAll(Code code) { return found(code) != nullptr; }

bool HubStreak::mayBeTheBooks(Code code) {
    const OfTheHub *row = found(code);
    return row == nullptr || row->mayBeTheBooks;
}

HubStreak::HubStreak(QString file) : m_file(std::move(file)) {
    QFile read(m_file);
    if (!read.open(QIODevice::ReadOnly))
        return;
    const QJsonObject kept = QJsonDocument::fromJson(read.readAll()).object();
    m_last = kept.value("code"_L1).toString();
    m_count = kept.value("count"_L1).toInt();
    m_settings = kept.value("settings"_L1).toString().toLatin1();
    if (const QDateTime since = timeOf(kept.value("since"_L1)); since.isValid())
        m_stop = Stop{.code = m_last,
                      .words = kept.value("words"_L1).toVariant().toStringList(),
                      .said = kept.value("said"_L1).toString(),
                      .since = since,
                      .tried = timeOf(kept.value("tried"_L1))};
}

bool HubStreak::failed(const Failure &why, const QByteArray &settings, const QDateTime &now) {
    // A book's own failure says nothing of the next one's, either way.
    if (!stopsAll(why.code()))
        return false;
    const QString code = why.codeName();
    const bool other = m_stop && m_stop->code != code;
    m_count = code == m_last ? m_count + 1 : 1;
    m_last = code;
    if (m_stop)
        m_stop = Stop{.code = code, .words = why.arguments(), .said = why.english(), .since = m_stop->since, .tried = now};
    else if (m_count >= attempts)
        m_stop = Stop{.code = code, .words = why.arguments(), .said = why.english(), .since = now, .tried = now};
    const bool began = m_stop && m_stop->since == now;
    if (m_stop)
        m_settings = settings;
    write();
    return began || other;
}

std::optional<QString> HubStreak::succeeded() {
    const std::optional<QString> was = m_stop ? std::optional(m_stop->code) : std::nullopt;
    resume();
    return was;
}

void HubStreak::resume() {
    m_last.clear();
    m_count = 0;
    m_settings.clear();
    m_stop.reset();
    QFile::remove(m_file);
}

bool HubStreak::settingsChanged(const QByteArray &settings) const { return m_stop && m_settings != settings; }

bool HubStreak::mayStart(const QDateTime &now) const {
    return !m_stop || m_stop->tried.addSecs(std::chrono::duration_cast<std::chrono::seconds>(probe).count()) <= now;
}

QJsonObject HubStreak::toJson() const {
    if (!m_stop)
        return {};
    return {{"code", m_stop->code},
            {"words", QJsonArray::fromStringList(m_stop->words)},
            {"said", m_stop->said},
            {"since", m_stop->since.toString(Qt::ISODate)},
            {"next", m_stop->tried.addSecs(std::chrono::duration_cast<std::chrono::seconds>(probe).count()).toString(Qt::ISODate)}};
}

Failure HubStreak::advice(Code code) {
    const OfTheHub *row = found(code);
    return Failure(row ? row->advice : Code::HubFixAi);
}

HubStreak::Told HubStreak::told(const QJsonObject &stopped) {
    const auto why = Failure::named(stopped.value("code"_L1).toString(), stopped.value("words"_L1).toVariant().toStringList());
    if (!why || !stopsAll(why->code()))
        return {.why = stopped.value("said"_L1).toString(), .todo = Failure(Code::HubFixAi).text()};
    return {.why = why->text(), .todo = advice(why->code()).text()};
}

void HubStreak::write() const {
    QJsonObject kept{{"code", m_last}, {"count", m_count}};
    if (m_stop) {
        kept.insert("words"_L1, QJsonArray::fromStringList(m_stop->words));
        kept.insert("said"_L1, m_stop->said);
        kept.insert("since"_L1, m_stop->since.toString(Qt::ISODateWithMs));
        kept.insert("tried"_L1, m_stop->tried.toString(Qt::ISODateWithMs));
        kept.insert("settings"_L1, QString::fromLatin1(m_settings));
    }
    QSaveFile file(m_file);
    if (!QDir().mkpath(QFileInfo(m_file).absolutePath()) || !file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(kept).toJson()) < 0
        || !file.commit())
        qCWarning(lcHub).noquote() << "Whether the hub's work stopped can't be kept in" << m_file;
}
