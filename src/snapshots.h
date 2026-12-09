#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <expected>
#include <optional>

#include "failure.h"
#include "hubplace.h"
#include "restic.h"

class Library;

// Why a snapshot is taken (ADR 0014): the nightly one, or a moment snapshot
// just before something that changes much at once, or when the person asks.
enum class SnapshotReason : std::uint8_t { Nightly, Asked, Sync, Import, Tidy, Merge, Restore, Upgrade, BulkChange };

// Where a computer keeps its snapshots: the repository, and the password
// restic opens it with. Chosen once, at setup, and kept in `state`
// (snapshots.json); the password is a 0600 file there, or on a hub one of
// systemd's credentials (omabook-snapshots in $CREDENTIALS_DIRECTORY), which
// is then read first. A destination elsewhere is another repository (SnapshotDestinations).
struct SnapshotPlace {
    QString state;
    ResticRepository repository;
    // On a hub, where its password is one of the hub's secrets (snapshots).
    std::optional<HubPlace> hub;
    // When this computer opened snapshots already kept there, with their
    // recovery key (#292): those taken before are never thinned here, as they
    // are what a lost computer left. Invalid when it made them itself.
    QDateTime adopted{};

    // This computer's: $XDG_STATE_HOME/omabook/snapshots.
    [[nodiscard]] static SnapshotPlace here();
    // The one kept in `state`, as a test or a hub chooses it.
    [[nodiscard]] static SnapshotPlace in(const QString &state);
    // A hub's: in its state folder, with its secret "snapshots" (systemd's
    // credential omabook-hub.snapshots, or the 0600 file HubPlace keeps).
    [[nodiscard]] static SnapshotPlace ofHub(const HubPlace &hub);
    // The repository chosen when none is: $XDG_DATA_HOME/omabook/snapshots.
    [[nodiscard]] static QString defaultRepository();
};

// What of a computer's goes into a library's snapshot besides the library
// folder (the database, copied whole, the books' files and covers): the
// settings, which hold no secrets (those are in the keyring), and the
// plugins' data/ folders (Notebooks' pages and recordings), without the
// plugins themselves, which can be installed again.
struct SnapshotContents {
    QString settingsFile;
    QString pluginsFolder;

    // This computer's: config.json and the plugins' folder.
    [[nodiscard]] static SnapshotContents here();
};

// The snapshots of a computer's libraries, made with restic (ADR 0014): what
// `omabook snapshot` and, on a hub, the daemon (#179) call. A snapshot is
// consistent: the library's database is copied inside its write turn (a
// batch, librarybatch.h), so no writer is half done in it, then restic keeps
// that copy and the files. Call these between writes, on the thread that
// writes, never inside a batch of another connection to the same library.
class Snapshots {
public:
    explicit Snapshots(SnapshotPlace place, SnapshotContents contents = SnapshotContents::here());

    // Whether snapshots are set up here: a repository chosen, with its password.
    [[nodiscard]] bool ready() const;
    // Whether a repository was chosen: set up once, though its password may be gone since.
    [[nodiscard]] bool chosen() const { return !m_place.repository.location.isEmpty(); }
    // Why they aren't ready: never set up, or their password gone (#296).
    [[nodiscard]] Failure unready() const;
    // Makes the repository at `repository` (the default one when empty) and
    // its password, and gives the password back as the recovery key: to show
    // once, for the person to keep, since nothing is restored without it.
    // With `recoveryKey`, it makes nothing: it opens the snapshots already
    // kept at `repository` (or where this computer keeps them, their password
    // gone) with it, and gives it back (#292).
    [[nodiscard]] std::expected<QString, Failure> setUp(const QString &repository = {}, const QString &recoveryKey = {});

    // The snapshots of another library kept here, as a lost computer's are.
    struct Elsewhere {
        QString library; // its folder, as it was where the snapshots were taken
        qsizetype snapshots = 0;
        QDateTime newest;
    };
    [[nodiscard]] std::expected<QList<Elsewhere>, Failure> elsewhere(const Library &library) const;

    struct Taken {
        QString id;             // the snapshot's, or the last one's when nothing changed
        bool unchanged = false; // nothing changed since the last one, so none was taken
    };
    // A library's database copied, with what else its snapshot holds: the
    // part of a snapshot that has to see the library alone, in its write turn
    // or a hub keeper's lock (HubSnapshots). Its folder goes with keep().
    struct Staged {
        QString root, tag, folder;
        QString device;           // the library's device id, its identity on the person's hubs (Spaces)
        QStringList paths;        // what restic keeps
        QStringList leftOut;      // whole paths left out of those
        QStringList leftOutNames; // files left out wherever they are
    };
    [[nodiscard]] std::expected<Staged, Failure> stage(const Library &library) const;
    // The snapshot of what was staged, taken by restic: see take().
    [[nodiscard]] std::expected<Taken, Failure> keep(const Staged &staged, SnapshotReason reason) const;

    // A snapshot of `library` now, for `reason`: stage() and keep(). A moment snapshot only when
    // something changed since the library's last one; a nightly one always.
    [[nodiscard]] std::expected<Taken, Failure> take(const Library &library, SnapshotReason reason) const;
    // A moment snapshot just before something risky, when snapshots are set
    // up here; nothing (no Taken) when they never were, and why not when
    // their password is gone.
    [[nodiscard]] std::expected<std::optional<Taken>, Failure> before(const Library &library, SnapshotReason moment) const;
    // The nightly snapshot when one is due at `now`, and then the thinning;
    // nothing when none is due or snapshots aren't set up.
    [[nodiscard]] std::expected<std::optional<Taken>, Failure> nightly(const Library &library, const QDateTime &now) const;

    // The library's snapshots, oldest first.
    [[nodiscard]] std::expected<QList<Restic::Snapshot>, Failure> list(const Library &library) const;
    // Forgets the library's snapshots that are kept no longer at `now`
    // (SnapshotRetention), and says how many.
    [[nodiscard]] std::expected<qsizetype, Failure> thin(const Library &library, const QDateTime &now) const;
    // The same of the library of that tag (libraryTag).
    [[nodiscard]] std::expected<qsizetype, Failure> thin(const QString &tag, const QDateTime &now) const;
    // The same of every library the repository holds snapshots of, those no
    // longer here too, so theirs don't grow without end (#430): never all of
    // a library's, as removing one forgets none of them (ADR 0023).
    [[nodiscard]] std::expected<qsizetype, Failure> thinAll(const QDateTime &now) const;
    [[nodiscard]] const SnapshotPlace &place() const noexcept { return m_place; }

    // The tags of a snapshot: "omabook", "library:<key>", "nightly" or
    // "moment", "reason:<why>", "state:<what it held>" and, since #436,
    // "device:<the library's device id>", which the person's hubs know it by
    // (LibraryUse) after its folder is gone.
    [[nodiscard]] static QString reasonName(SnapshotReason reason);
    [[nodiscard]] static QString libraryTag(const Library &library);
    // The same of the library in the folder `root`, opened or not.
    [[nodiscard]] static QString libraryTagOf(const QString &root);
    // A new password, as a recovery key: 160 random bits as 32 letters and digits in groups of four.
    [[nodiscard]] static QString newRecoveryKey();

private:
    [[nodiscard]] std::expected<QList<Restic::Snapshot>, Failure> listOf(const QString &tag) const;
    // Forgets of what is `listed` what is kept no longer at `now`, library by library.
    [[nodiscard]] std::expected<qsizetype, Failure> thinOf(const std::expected<QList<Restic::Snapshot>, Failure> &listed,
                                                           const QDateTime &now) const;
    // Makes a new repository at `made`, or opens the one there with the password kept here.
    [[nodiscard]] std::expected<QString, Failure> makeThere(ResticRepository made);
    // Opens what is kept at `made` with `key`, and keeps both as this place's.
    [[nodiscard]] std::expected<QString, Failure> openThere(ResticRepository made, const QString &key);
    // Keeps where the snapshots are, and since when they are opened here.
    [[nodiscard]] std::expected<void, Failure> chose(const ResticRepository &made, const QDateTime &adopted);

    SnapshotPlace m_place;
    SnapshotContents m_contents;
};
