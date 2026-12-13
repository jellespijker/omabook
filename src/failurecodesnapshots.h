// The codes of Failure for snapshots of a library, their destinations, going
// back to one, forgetting them and their warnings (ADR 0014, ADR 0025): the
// part of FailureCodes::Code (failurecode.h) that they are, included inside
// it and nowhere else, as their words are kept apart in failuresnapshots.cpp.

#pragma once

// Enumerators read inside FailureCodes::Code, which clang-format can't see from here.
// The last has no comma: failurecode.h puts it after the include, for moc.
// clang-format off
    // Snapshots of a library, made with restic (services, #181).
    SnapshotsNotSetUp,      // {}
    SnapshotsSetUpAlready,  // {repository}
    SnapshotPasswordUnkept, // {the system's reason}
    SnapshotNotCopied,      // {the database's reason}
    ResticMissing,          // {program}
    ResticFailed,           // {what restic said}
    ResticNoAnswer,         // {repository, seconds}
    ResticNoRepository,     // {repository}
    ResticWrongPassword,    // {repository}
    // Opening snapshots already kept (#292).
    SnapshotRepositoryExists, // {repository}
    SnapshotKeyRefused,       // {repository, why}
    SnapshotPasswordOther,    // {where the password is kept}
    // Going back to a snapshot (#183).
    SnapshotNotFound,      // {id}
    SnapshotIdAmbiguous,   // {id}
    SnapshotNotRestored,   // {why}
    SnapshotBookNotFound,  // {book}
    SnapshotBookAmbiguous, // {book}
    RestoreBookGone,       // {title}
    RestoreFolderTaken,    // {folder}
    RestoreNothingAsked,   // {}
    // Forgetting snapshots the person chooses (#434, ADR 0025).
    SnapshotForgetUnknown, // {id}: no snapshot kept here begins with it
    SnapshotNewestInUse,   // {id}: the newest snapshot of a library in use
    // Forgetting every snapshot of a library no longer in use (#436).
    SnapshotLibraryInUse,      // {folder}: one of this computer's libraries
    SnapshotLibraryNone,       // {folder}: no snapshot of it is kept here
    SnapshotLibraryOnHub,      // {folder, hub}: a hub keeps it, paired with it, for the person's computers
    SnapshotLibraryHubUnasked, // {hub}: whether it keeps it couldn't be asked (why is said beside it)
    SnapshotLibraryHubOlder,   // {hub}: its Omabook doesn't say whose its libraries are
    SnapshotLibraryUnknown,    // {folder}: its snapshots don't say which library it is to the hubs
    // Where else the snapshots are kept (services, #182).
    DestinationAbsent,            // {name, folder}: a second disk not plugged in, or not mounted
    DestinationUnknown,           // {name}
    DestinationNameTaken,         // {name}
    DestinationNameInvalid,       // {name}
    DestinationPasswordInPlace,   // {location}: a password in it, which the choices would hold in the clear
    DestinationIsTheRepository,   // {location}
    DestinationCredentialMissing, // {the credential's name}
    DestinationsNotCopied,        // {the destinations' names}
    // Warnings of the snapshots, each saying what to do (services, #184).
    SnapshotPasswordMissing,  // {repository, where its password goes}
    SnapshotDiskAbsent,       // {destination, its folder}
    SnapshotsUnreadable,      // {repository, what restic said}
    SnapshotFailed,           // {repository, what restic said}
    NoSnapshotYet,            // {library, repository}
    SnapshotTooOld,           // {library, repository}, counted: hours
    SnapshotCheckFailed,      // {repository, what restic said}
    SnapshotCheckOverdue,     // {repository}, counted: days
    SnapshotDataCheckFailed,  // {repository, what restic said}
    SnapshotDataCheckOverdue, // {repository}, counted: days
    SnapshotDiskNearlyFull,   // {repository, room left}
    NoSecondDiskCopy,         // {}
    NoCopyAway                // {}
    // clang-format on
