#pragma once

#include <QJsonObject>
#include <QString>
#include <expected>
#include <functional>

#include "failure.h"
#include "hubchanges.h"

class HubKeeper;
class HubRequests;

// The hub's libraries as its owner's computers see and set them (#329, ADR
// 0023), each by its name alone, a folder in the hub's folder of libraries:
// never a path.
//   {"request": "libraries"}: {"libraries": [{"name", "books"}] (those it keeps),
//    "aside": [the names of those set aside], "changes": [the latest, the newest first]};
//   {"request": "library-make", "name"}: a new library made, and kept from now on;
//   {"request": "library-keep", "name", "keep"}: one kept no more, as it stands, or kept again.
// A change is answered as "libraries" is, and recorded with the computer that
// asked for it (library-changes.json in the hub's state) before it is made.
class HubLibraries {
public:
    HubLibraries(HubKeeper &keeper, const QString &state);

    // Whether `name` may name a library made from a computer: letters, digits,
    // spaces, dashes and underscores, not starting with a space, 64 at most.
    [[nodiscard]] static bool isName(const QString &name);

    [[nodiscard]] std::expected<QJsonObject, Failure> status() const;
    [[nodiscard]] std::expected<QJsonObject, Failure> make(const QJsonObject &asked);
    [[nodiscard]] std::expected<QJsonObject, Failure> keep(const QJsonObject &asked);
    // "libraries", "library-make" and "library-keep".
    void addTo(HubRequests &requests);

private:
    std::reference_wrapper<HubKeeper> m_keeper;
    HubChanges m_changes;
};
