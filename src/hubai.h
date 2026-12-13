#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <expected>
#include <functional>
#include <memory>
#include <optional>

#include "aicapability.h"
#include "failure.h"

class CapabilityTest;
class HubChanges;
class HubRequests;
class SecretStore;
class Settings;
struct HubAiChoice;

// The hub's AI, as its owner's computers see and set it (#329, ADR 0023), in
// the hub's own settings (HubPlace::settings) and secrets, and nowhere else.
// Asked over the daemon's socket, and through a computer's session:
//   {"request": "ai"}: how it stands: {"provider", "address", "model", "hosted" (allowed), "key" (whether one is
//    set, never the key), "key_from_environment", "in_clear", "providers", "usable" (the capability's status),
//    "unreadable" (its config.json), "changes" (the latest, the newest first), "test" (the last Test's outcome, with
//    the "capability" it tested), and "pictures": the same of the model that sees a phone's photos (#457),
//    {"provider", "address", "model", "hosted", "key", "key_from_environment", "in_clear", "providers", "usable"}};
//   {"request": "ai-set", ...} (HubAiRequest): one change, checked whole before anything is touched. Where it
//    allows hosted work, it is made only with "confirm": {"books"} naming at least as many books as wait; without,
//    {"applied": false, "confirm": {"books", "requests", "characters", "to"}} says what would be sent. A change of
//    the model that sees pictures sends no book, so it asks for no count, and the hub's work goes on as it went;
//   {"request": "ai-test", "hosted_once", "capability"}: one small request from the hub, with no book's text,
//    through what is set, of the quick model or, with "capability": "pictures", with a picture of a drawn word;
//    answered at once with {"test": {"state": "running"}}, "ai" then says how it went (CapabilityTest).
//
// Each change is recorded with the computer that asked for it (ai-changes.json
// in the hub's state) before it is made; one that can't be recorded isn't made.
class HubAi {
public:
    // What waits for the hub's work: how many books, and about how much they send.
    struct Waiting {
        qint64 books = 0, requests = 0, characters = 0;
    };

    struct Parts {
        QString settings;                            // the hub's config.json
        QString state;                               // its state folder
        std::reference_wrapper<SecretStore> secrets; // where its keys go: the one the registry reads
        std::function<std::expected<Waiting, Failure>()> waiting;
        std::function<void()> changing; // told just before a change is written: nothing more goes the old way
        std::function<void()> changed;  // and once it is: the work goes on by it
    };

    explicit HubAi(Parts parts);
    ~HubAi();
    HubAi(const HubAi &) = delete;
    HubAi &operator=(const HubAi &) = delete;
    HubAi(HubAi &&) = delete;
    HubAi &operator=(HubAi &&) = delete;

    [[nodiscard]] QJsonObject status() const;
    [[nodiscard]] std::expected<QJsonObject, Failure> set(const QJsonObject &asked);
    [[nodiscard]] std::expected<QJsonObject, Failure> test(const QJsonObject &asked);
    // "ai", "ai-set" and "ai-test".
    void addTo(HubRequests &requests);

private:
    [[nodiscard]] HubChanges changes() const;
    [[nodiscard]] std::expected<void, Failure> record(const HubAiChoice &choice, const QString &computer) const;
    [[nodiscard]] QJsonObject tested() const;
    // What waits for a yes before `choice` is made: none when it allows no hosted work on the books, or was confirmed.
    [[nodiscard]] std::expected<std::optional<Waiting>, Failure> unconfirmed(const HubAiChoice &choice) const;

    Parts m_parts;
    std::unique_ptr<Settings> m_tried; // what the Test under way asks by; outlives it
    std::unique_ptr<CapabilityTest> m_test;
    Capability m_testing = Capability::Quick; // what it tests
};
