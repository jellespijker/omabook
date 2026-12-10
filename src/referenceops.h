#pragma once

#include <QJsonObject>
#include <QString>
#include <QtTypes>
#include <expected>

#include "library.h"
#include "referencelookup.h"

// What `omabook graph lookup` and its MCP tools do (#442), written once: the
// things a reference work found several pages of, waiting for the person's
// word, and that word. Only of things the reader knows: nothing is told or
// asked from past their place.
namespace ReferenceOps {

// The things that wait, in those of `works` that are on: {"waiting": [{"thing", "name", "work", "candidates": [{"id", "title"}]}]}.
[[nodiscard]] QJsonObject waiting(const Library &library, const ReferenceLookup::Works &works);
// The person's choice of a page for a thing, by its id; or that it is none
// of them. `work` may be empty when one work alone waits on the thing.
// Answers {"thing", "name", "work", "placed"} or {"thing", "name", "work", "refused": true}.
[[nodiscard]] std::expected<QJsonObject, QString> pick(const Library &library, qint64 thing, const QString &work, const QString &id,
                                                       const ReferenceLookup::Works &works);
[[nodiscard]] std::expected<QJsonObject, QString> refuse(const Library &library, qint64 thing, const QString &work,
                                                         const ReferenceLookup::Works &works);

} // namespace ReferenceOps
