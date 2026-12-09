#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <expected>
#include <optional>
#include <utility>

#include "failure.h"

// Where a hub keeps the snapshots another of the person's hubs, or one of
// their computers, sends it (#196, ADR 0014: a Destination): one restic
// repository for each of the sender's destinations, in a folder of that
// computer's own (<folder>/<computer>/<repository>), laid out as restic lays
// out a repository on a disk, so the person can restore from it there too.
// What is kept is encrypted by restic with the sender's password, which this
// hub never has: it keeps the snapshots, and can't read them.
//
// Asked through the computer's session (HubSession), never a shell: the
// request `store`, answered by the session itself, beside the daemon, as no
// library is written (so two hubs that keep each other's snapshots, copying
// at the same hour, never wait on each other's daemons). The computer is the
// session's key's, whatever the line says; a request names the repository and
// one of restic's files in it (config, or keys|locks|snapshots|index|data/<id>),
// never a path:
//
//   {"op": "create"}                                   → {}
//   {"op": "stat", "path": <file>}                     → {"exists": bool, "size": <bytes>}
//   {"op": "list", "type": <keys|locks|...|data>}      → {"files": [{"name", "size"}]}
//   {"op": "get", "path": <file>, "at": <offset>, "length": <at most piece>} → {"data": <base64>, "size": <the whole>}
//   {"op": "put", "path": <file>, "at": <offset>, "data": <base64>, "last": bool} → {"size": <so far>}
//   {"op": "remove", "path": <file>}                   → {"removed": bool}
//
// The owner's computers also see what it keeps, and remove a store whole
// (#439, ADR 0025): ownerRequests() of the session:
//
//   {"request": "stores"}                                   → {"stores": [{"store" ("<computer>/<name>"), "computer", "name", "size",
//   "written"}]}
//   {"request": "store-remove", "computer": <its computer>, "name": <the store>} → {"store": {...}}
//
// Nothing else removes one: unlinking or forgetting its computer leaves it,
// since a lost computer's store is what its restore needs.
//
// A file comes a piece at a time, in order, into a file of its own beside it,
// and takes its place only with its last piece, so a copy cut short leaves no
// half a file where restic would read one.
class HubStore {
public:
    // The most of a file one request carries, before base64: a line well within HubDaemon::longestLine.
    static constexpr qsizetype piece = qsizetype{512} * 1024;

    explicit HubStore(QString folder) : m_folder(std::move(folder)) {}

    // <state>/stores on a hub.
    [[nodiscard]] static QString in(const QString &state);

    [[nodiscard]] std::expected<QJsonObject, Failure> answer(const QJsonObject &asked, const QString &computer) const;

    // A store, by the computer it is kept for and its name there: "<computer>/<name>" as it is shown.
    struct Named {
        QString computer;
        QString name;

        [[nodiscard]] QString shown() const { return computer + u'/' + name; }
        // As it is shown; none when that isn't one.
        [[nodiscard]] static std::optional<Named> parse(const QString &shown);
        bool operator==(const Named &) const = default;
    };
    // A store the hub keeps: which, its bytes, and when a file of it was last written.
    struct Kept {
        Named store;
        qint64 size = 0;
        QDateTime written;
    };
    [[nodiscard]] QList<Kept> kept() const;
    // Removes `store`, whole.
    [[nodiscard]] std::expected<Kept, Failure> remove(const Named &store) const;

    // The owner's requests about the stores, by their name, each answered
    // here for the computer `by` that asked: `stores` lists them,
    // `store-remove` removes one.
    using OwnerRequest = std::expected<QJsonObject, Failure> (HubStore::*)(const QJsonObject &asked, const QString &by) const;
    [[nodiscard]] static const QMap<QString, OwnerRequest> &ownerRequests();
    [[nodiscard]] std::expected<QJsonObject, Failure> listed(const QJsonObject &asked, const QString &by) const;
    [[nodiscard]] std::expected<QJsonObject, Failure> removed(const QJsonObject &asked, const QString &by) const;

private:
    QString m_folder;
};
