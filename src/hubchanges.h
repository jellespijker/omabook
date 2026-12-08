#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <expected>
#include <utility>

#include "failure.h"

// What the hub owner's computers changed of a hub (#329, ADR 0023): each
// change with when, and which computer made it, kept in a file of the hub's
// state, the newest first. A change is recorded before it is made, and one
// that can't be recorded isn't made. A key is never part of what is kept.
class HubChanges {
public:
    // How many changes a record keeps.
    static constexpr qsizetype kept = 100;

    explicit HubChanges(QString file) : m_file(std::move(file)) {}

    [[nodiscard]] const QString &file() const noexcept { return m_file; }
    // `change` kept with "at" and "computer", first; refused (HubChangeUnrecorded)
    // where the record can't be written, or is there and can't be read.
    [[nodiscard]] std::expected<void, Failure> record(const QString &computer, QJsonObject change) const;
    // The newest `count` of them.
    [[nodiscard]] QJsonArray latest(qsizetype count = kept) const;

private:
    QString m_file;
};
