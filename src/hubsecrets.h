#pragma once

#include <QString>

#include "hubplace.h"
#include "secretstore.h"

// A hub's keys for its AI (#329): kept in the hub's own secrets
// (HubPlace::secret), where a computer puts them, since a hub has no keyring.
// What the hub never was given is asked of `otherwise`, the keyring a hub run
// beside a desktop could read before. Nothing kept there is ever written or
// forgotten by a computer.
class HubSecrets : public SecretStore {
public:
    HubSecrets(HubPlace place, SecretStore &otherwise) : m_place(std::move(place)), m_otherwise(otherwise) {}

    bool lasting(QString *why = nullptr) const override;
    QString get(const QString &name) const override;
    // SecretStore's own signature, which every store overrides.
    // ast-grep-ignore: prefer-expected-over-error-out-param
    bool put(const QString &name, const QString &secret, QString *error = nullptr) override;
    bool forget(const QString &name) override;

    // The name of the hub's secret file for the secret called `name`: a word, whatever the name holds.
    [[nodiscard]] static QString fileOf(const QString &name);

private:
    HubPlace m_place;
    SecretStore &m_otherwise;
};
