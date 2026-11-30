#pragma once

#include <QByteArray>
#include <QList>
#include <QNetworkAccessManager>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <expected>

#include "failure.h"
#include "historynote.h"

// Asking Wikidata for the real events of a name (#321, ADR 0020). Only the
// name and the languages to search it in are sent: nothing of the book, the
// reader or their place. What comes back is data: bounded, checked, and read
// only for each item's id, name, description and date.
//
// An event is one the source knows by exactly that name (a label or an alias,
// case, accents and a leading article aside) and dates, by a point in time
// (P585) or a start and an end (P580, P582), to a year or finer.
namespace Wikidata {

struct Found {
    QList<History::Item> events; // the namesakes with a date
    bool more = false;           // there may be namesakes that weren't read
};

class Source {
public:
    // At www.wikidata.org, or at a stand-in on this computer that
    // OMABOOK_WIKIDATA_API names: what the tests use, and nothing an address
    // can reach.
    Source();

    // Waits for the answers. `languages` are two or three letter codes.
    [[nodiscard]] std::expected<Found, Failure> find(const QString &name, const QStringList &languages);

    // A name as it is compared: its case, accents and a leading article aside.
    [[nodiscard]] static QString compared(const QString &name);
    // The ids of the entries of a search answer that go by exactly this name,
    // and whether the answer may have left some out.
    struct Matches {
        QStringList ids;
        bool more = false;
    };
    [[nodiscard]] static std::expected<Matches, Failure> matching(const QByteArray &answer, const QString &name);
    // Of these entities of an answer, those that are dated, in the order asked.
    [[nodiscard]] static std::expected<QList<History::Item>, Failure> dated(const QByteArray &answer, const QStringList &ids,
                                                                            const QString &language);

private:
    [[nodiscard]] std::expected<QByteArray, Failure> get(const QList<std::pair<QString, QString>> &query);

    QUrl m_api;
    QNetworkAccessManager m_network;
};

} // namespace Wikidata
