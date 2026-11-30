#pragma once

#include <QJsonObject>
#include <QString>
#include <QtTypes>
#include <expected>

#include "graph.h"
#include "historylookup.h"
#include "library.h"

// What `omabook chronology lookup` and the window's event card do (#321),
// written once: dating one event, or a book's, from Wikidata, and the
// person's word on what was found. Only of events the reader knows: nothing
// is told, asked or looked up from past their place.
namespace HistoryOps {

// What `model` is asked when namesakes need the passage; none leaves that to the person.
using HistoryLookup::Model;

// Looks one event up. Answers {"event", "name", "history": note}.
[[nodiscard]] std::expected<QJsonObject, QString> lookUp(const Library &library, qint64 event, const Model &model);
// The events of a book named as real history and not looked up yet, as far as
// it was read. Answers {"book", "looked", "dated", "asked", "problems"}.
[[nodiscard]] std::expected<QJsonObject, QString> lookUpBook(const Library &library, qint64 book, const Model &model);
// The person's choice of a candidate, by its id; or that it is none of them.
[[nodiscard]] std::expected<QJsonObject, QString> pick(const Library &library, qint64 event, const QString &id);
[[nodiscard]] std::expected<QJsonObject, QString> refuse(const Library &library, qint64 event);
// The events the reader knows that wait for their word: {"waiting": [...]}.
[[nodiscard]] QJsonObject waiting(const Library &library);

} // namespace HistoryOps
