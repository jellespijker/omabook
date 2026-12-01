#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <expected>
#include <optional>
#include <utility>

#include "failure.h"

// The observers of this hub (#335, ADR 0019): each something the owner lets
// read the hub's report and nothing else, such as a home automation system.
// It is not a computer: it is in no list of computers, names no owner, and
// opens no session. Its key is written to the hub user's authorized_keys with
// `restrict` and the forced command `omabook hub observe --key <fingerprint>`,
// the key as its type and its Base64 alone, and what the owner chose for it in
// observers.json in the hub's state.
//
// A key has one role. One that authorized_keys, authorized_keys2 or the
// container's keys of the owner's (~/ssh/admit_keys) hold already, or that is
// a linked computer's, is refused here, and an observer's is refused as a
// computer's (HubComputers::link).
class HubObservers {
public:
    // How many a hub takes: each may keep the daemon busy a little.
    static constexpr qsizetype most = 16;

    struct Observer {
        QString fingerprint; // its key's, "SHA256:..."
        QString key;         // "ssh-ed25519 AAAA..."
        QString library;     // the one whose reading it is told
        bool titles = false; // whether titles and covers go to it
        QDateTime added;
        QString addedBy = {}; // the computer that added it, by its name then
    };

    // What the owner asks an observer to be added with.
    struct Asked {
        QString key; // "ssh-ed25519 AAAA...", and nothing else
        QString library;
        bool titles = false;
        QString by = {}; // the computer that asks
    };

    // A key the hub's sshd shows, for the observer to pin.
    struct HostKey {
        QString type;        // "ssh-ed25519"
        QString fingerprint; // "SHA256:..."
    };

    // As HubComputers': the hub's state, the authorized_keys sshd reads, and
    // the program (and its first arguments) a key runs.
    HubObservers(QString state, QString authorizedKeys, QStringList program)
        : m_state(std::move(state)), m_authorizedKeys(std::move(authorizedKeys)), m_program(std::move(program)) {}

    // Adds the observer, or changes what one with this key was added with.
    [[nodiscard]] std::expected<Observer, Failure> add(const Asked &asked);
    // Takes its key away: the next time it asks, it is refused.
    [[nodiscard]] std::expected<Observer, Failure> remove(const QString &fingerprint);

    [[nodiscard]] QList<Observer> observers() const;
    [[nodiscard]] std::optional<Observer> byFingerprint(const QString &fingerprint) const;
    // The fingerprints of those the computer `name` added, which stay when it goes.
    [[nodiscard]] QStringList addedBy(const QString &name) const;
    // Whether `key` (as SshKey::line writes it) is an observer's: by what is
    // kept, or by an observer's line in authorized_keys.
    [[nodiscard]] std::expected<bool, Failure> isObservers(const QString &key) const;

    // The host keys of the sshd that serves this hub: the container's, in
    // ~/ssh beside ~/.ssh, when there is one, else the system's in /etc/ssh.
    [[nodiscard]] QList<HostKey> hostKeys() const;

private:
    // Refused when `key` has a role other than this observer's own.
    [[nodiscard]] std::expected<void, Failure> unclaimed(const QString &key, const QString &fingerprint) const;
    [[nodiscard]] QString home() const;
    [[nodiscard]] std::expected<void, Failure> keep(const QList<Observer> &observers) const;

    QString m_state;
    QString m_authorizedKeys;
    QStringList m_program;
};
