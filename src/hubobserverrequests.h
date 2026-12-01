#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <functional>

class HubObservers;

// What the owner's computers ask of their hub about its observers (#335, ADR
// 0019), through their session, which has said by then that the computer is
// the owner's:
//
//   {"request": "observers"}  → {"observers": [{"fingerprint", "library", "titles", "added", "added_by"}]}
//   {"request": "observer-add", "key": "ssh-ed25519 AAAA...", "library": <name, or none for the hub's one>,
//    "titles": false}       → {"observer": {...}, "host_keys": [{"type", "fingerprint"}]}
//   {"request": "observer-remove", "fingerprint": "SHA256:..."}  → {"observer": {...}}
//
// The library is one the daemon says it keeps, asked of it before anything is
// written. The hub itself lists and removes them too (`omabook hub observer`
// run there by its user), which no key's forced command can.
namespace HubObserverRequests {

[[nodiscard]] const QStringList &names();

// The answer to `asked`, one of names(), by the computer `by` (empty on the
// hub itself); `relay` asks the daemon one line, for an add.
using Relay = std::function<QByteArray(const QByteArray &request)>;
[[nodiscard]] QJsonObject answer(const QJsonObject &asked, HubObservers observers, const Relay &relay, const QString &by);

} // namespace HubObserverRequests
