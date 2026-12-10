#include "scriptreferencework.h"

#include <utility>

ScriptReferenceWork::ScriptReferenceWork(Reference::Declaration declaration, std::shared_ptr<ScriptGate> gate,
                                         std::chrono::milliseconds patience)
    : m_declaration(std::move(declaration)), m_gate(std::move(gate)), m_patience(patience) {}

std::shared_ptr<Reference::Work> ScriptReferenceWork::of(const ScriptPlugin &plugin) {
    const auto &declared = plugin.manifest().reference;
    if (!declared)
        return nullptr;
    // The script may take its whole time, and the thread it runs on as long again to get to it.
    const std::chrono::milliseconds patience = plugin.timeLimit() * 2 + std::chrono::milliseconds(1000);
    return std::make_shared<ScriptReferenceWork>(*declared, plugin.gate(), patience);
}

std::expected<QJsonValue, Failure> ScriptReferenceWork::searched(const QString &name, const QByteArray &answer) {
    return call(QStringLiteral("searched"), {name, QString::fromUtf8(answer)});
}

std::expected<QJsonValue, Failure> ScriptReferenceWork::read(const QString &id, const QByteArray &answer) {
    return call(QStringLiteral("read"), {id, QString::fromUtf8(answer)});
}

std::expected<QJsonValue, Failure> ScriptReferenceWork::call(const QString &function, const QJsonArray &arguments) {
    // Its own, so a caller that gave up waiting leaves nothing dangling.
    struct Answer {
        QJsonValue value;
        QString problem;
    };
    const auto answer = std::make_shared<Answer>();
    QString error;
    const bool asked = m_gate->run(
        [answer, function, arguments](ScriptPlugin &plugin) { answer->value = plugin.callNow(function, arguments, &answer->problem); },
        m_patience, &error);
    if (!asked)
        return std::unexpected(Failure::said(error));
    if (!answer->problem.isEmpty())
        return std::unexpected(Failure::said(answer->problem));
    return answer->value;
}
