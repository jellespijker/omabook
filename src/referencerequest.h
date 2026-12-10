#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QString>
#include <QUrl>
#include <expected>

#include "failure.h"
#include "referencework.h"

// The one way a reference work reaches the outside (#442, ADR 0026): a
// request core makes, never the plugin. It goes to the work's declared host
// only, with only a name or an id an earlier answer held, without cookies,
// saying who asks and nothing of the person; and what comes back is bounded.
// Wikidata's lookups (wikidata.h) go the same way.
namespace ReferenceRequest {

// The most read of one answer, and waited for it.
constexpr qint64 mostBytes = qint64{8} * 1024 * 1024;

// Waits for the answer to a GET of `url`. `who` names the work in a failure.
[[nodiscard]] std::expected<QByteArray, Failure> get(QNetworkAccessManager &network, const QUrl &url, const QString &who);

// A work's search for a name, or its page of an id: at its host, or at a
// stand-in on this computer that OMABOOK_REFERENCE_STANDIN names
// ("http://127.0.0.1:8080"), what the tests use and nothing an address can reach.
[[nodiscard]] QUrl search(const Reference::Declaration &work, const QString &name);
[[nodiscard]] QUrl page(const Reference::Declaration &work, const QString &id);

} // namespace ReferenceRequest
