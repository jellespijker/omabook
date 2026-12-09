#pragma once

#include <QJsonArray>
#include <QJsonValue>
#include <chrono>
#include <memory>

#include "referencework.h"
#include "scriptplugin.h"

// A reference work that is a script plugin's (#442): its `searched` and
// `read` functions, called on the plugin's thread from whichever thread
// looks things up. It holds the plugin's gate, not the plugin, so it outlives
// it and says so once the plugin is gone.
class ScriptReferenceWork : public Reference::Work {
public:
    ScriptReferenceWork(Reference::Declaration declaration, std::shared_ptr<ScriptGate> gate, std::chrono::milliseconds patience);

    // The work a running plugin is, or none for a plugin that is no reference work.
    [[nodiscard]] static std::shared_ptr<Reference::Work> of(const ScriptPlugin &plugin);

    [[nodiscard]] const Reference::Declaration &declaration() const override { return m_declaration; }
    [[nodiscard]] bool here() const override { return m_gate->isOpen(); }
    [[nodiscard]] std::expected<QJsonValue, Failure> searched(const QString &name, const QByteArray &answer) override;
    [[nodiscard]] std::expected<QJsonValue, Failure> read(const QString &id, const QByteArray &answer) override;

private:
    [[nodiscard]] std::expected<QJsonValue, Failure> call(const QString &function, const QJsonArray &arguments);

    Reference::Declaration m_declaration;
    std::shared_ptr<ScriptGate> m_gate;
    std::chrono::milliseconds m_patience;
};
