// The codes of Failure for the hub, the computers linked to it, their syncs with it, and what is
// set on it or a computer: the part of FailureCodes::Code (failurecode.h) that they are, included
// inside it and nowhere else, as their words are kept apart in failurehub.cpp.

#pragma once

// Enumerators read inside FailureCodes::Code, which clang-format can't see from here.
// The last has no comma: failurecode.h puts it after the include, for moc.
// clang-format off
    // The hub (#179): the libraries it keeps, alone, and the requests it takes over its socket.
    LibraryKeptByHub,    // {folder, the daemon's process}
    HubNotRunning,       // {socket}
    HubRunning,          // {socket}
    HubCantListen,       // {socket, the system's reason}
    HubNoLibraries,      // {}: no folder chosen for its libraries yet
    HubNoLibraryYet,     // {the hub's folder of libraries}
    HubNoSuchLibrary,    // {name}
    HubLibraryUnnamed,   // {}: it keeps more than one, and the request named none
    HubUnknownRequest,   // {request}
    HubBadRequest,       // {}
    HubSecretOpen,       // {file}: others may read it
    HubSecretUnreadable, // {file, the system's reason}
    // A person's computers linked to their hub (#180, ADR 0012).
    HubProtocol,        // {the protocol it speaks}: no hello in it first
    HubOnlySession,     // {the command the client asked for}
    HubNotAComputer,    // {}: the key isn't linked
    HubNotOwner,        // {}: the computer isn't its owner's
    HubBadSignature,    // {}
    HubBadKey,          // {}
    HubBadComputerName, // {name}
    HubNoSuchComputer,  // {name}
    HubKeysUnwritable,  // {file, the system's reason}
    HubKeyUnmade,       // {file, the system's reason}
    HubUnreachable,     // {host, what ssh said}
    HubNotLinked,       // {host}
    // A computer's sync with its hub (#188, ADR 0011).
    HubSessionEnded,     // {host}: ssh didn't start, or the session ended before it answered
    HubKeyNotHeld,       // {host}: ssh lets in without the hub's key, so nothing holds it to the session (#252)
    HubSyncHubOlder,     // {library, its format there, this computer's}: Omabook on the hub is to be updated
    HubSyncHubNewer,     // {library, its format there, this computer's}: Omabook on this computer is to be updated
    HubSyncUnguarded,    // {}: Omabook on the computer is from before the sync guard (#187, #211)
    HubSyncHubNoPlan,    // {host}: Omabook on the hub sends no plan for the sync guard (#211)
    HubSyncNotBegun,     // {}: no sync of this computer's is under way on the hub
    HubSyncNoComputer,   // {}: asked by no computer's key
    HubSyncRefused,      // {what was asked}
    HubSyncNotGiven,     // {file}: not a file of the library's books, nor a plugin's file kept for it
    RemoteNoFolder,      // {computer, what it said}
    HubSyncUnwritten,    // {the system's reason}
    HubSyncNoPlace,      // {where}: not in the sync's own folders
    HubSyncDryRun,       // {}: a dry run writes nothing
    HubSyncNotYours,     // {}: plugins' files, for a library not one of the hub library's own computers (#212)
    HubSyncNotPaired,    // {library}: the computer's library isn't paired with the hub's, nor asked to pair (#214)
    HubWorkCancelled,    // {}: the hub's background work (#192) stopped before it ended, so nothing of it was kept
    HubWorkChanged,      // {title}: the book's graph changed while the hub worked on it, so it is done again
    HubWorkNoFolder,     // {folder}: where the hub works on a copy of a library can't be made
    HubWorkUnfinished,   // {title}: the graph of the book wasn't built to its end
    HubWorkClaimed,      // {title}: another of the person's hubs claimed the book's graph meanwhile (#196)
    HubStoreRefused,     // {what was asked}: no file of a restic repository the hub keeps for a computer (#196)
    HubStoreUnwritable,  // {file, the system's reason}
    HubDevicesChoice,    // {what was chosen, as what}: no choice for phones and e-readers on the hub (#193)
    HubPhoneChoice,      // {what was asked}: no choice for a phone's photos on the hub (#390)
    HubPhoneNoneWaiting, // {}: no photo from a phone waits to be read
    HubPhoneReading,     // {}: the photos sent before are being read now
    HubPhoneFull,        // {the most that wait}: as many photos wait as the hub keeps
    HubPhoneUnkept,      // {the file}: a photo couldn't be kept, or read back, on the hub
    HubBadObserverKey,   // {}: not an ed25519 public key's type and Base64 alone (#335)
    HubKeyHasRole,       // {}: the key is a computer's, an observer's or the owner's already
    HubNoSuchObserver,   // {fingerprint}
    HubTooManyObservers, // {the most a hub takes}
    HubObserversUnread,  // {the file}: the list of observers is there and can't be read
    HubWorkNoCopy,       // {library, why}: the copy the hub works on couldn't be made or opened
    HubNoObservers,      // {host}: its Omabook is from before observers
    HubNoSuchStore,      // {computer/name}: no store the hub keeps for one of the person's computers (#439)
    HubStoreUnremoved,   // {computer/name}: a file of it couldn't be removed
    HubNoStores,         // {host}: its Omabook is from before its stores could be listed
    HubNoneLinked,       // {}: no hub was named, and this computer is linked to none
    HubWhichOne,         // {}: no hub was named, and this computer is linked to more than one
    // What to do when the hub's background work stopped (#329).
    HubFixReach, // {}: its AI server doesn't answer
    HubFixKey,   // {}: no key, or one refused
    HubFixModel, // {}: no such model, or one that can't do the work
    HubFixLimit, // {}: over a rate or a quota
    HubFixAi,    // {}: anything else of the AI
    HubFixDisk,  // {}: the hub can't write where it works
    // A hub's AI set from a linked computer (#329).
    HubAiField,          // {the field}: not taken as it was given
    HubAiAddress,        // {}: no address the hub takes for an AI server
    HubChangeUnrecorded, // {the file}: the change can't be recorded, so it isn't made
    HubTooOld,           // {host}: its Omabook is from before the request
    // A hub's libraries, background work and backups set from a linked computer (#329).
    HubSetField,           // {the field}: not taken as it was given, so nothing was changed
    HubLibraryName,        // {name}: no name for a library on the hub
    HubLibraryExists,      // {name}
    HubLibraryNotMade,     // {name, why}
    HubLibraryNotAside,    // {name}: no library of that name is set aside
    HubDestinationOutside, // {the folder}: a destination on the hub's own disks is a folder in it
    // What `omabook set` was given, for a computer or a hub (BookSetting, #188).
    DetailsUnreadable,  // {file}
    DetailsNotAnObject, // {file}
    PictureUnreadable,  // {file}
    StatusUnknown,      // {}
    DetailsAtNotATime,  // {}
    IdentifierUnformed, // {what was given}

    // A number that isn't one, or is out of range, changes nothing (#230).
    SeriesIndexNotANumber, // {what was given}
    RatingNotStars,        // {what was given}
    FinishedNotADay,       // {what was given} (#286)
    SectionPastEnd         // {the last section, what was given}
    // clang-format on
