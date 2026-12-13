// The codes of Failure for e-readers and phones, and the port Omabook serves on: the part of
// FailureCodes::Code (failurecode.h) that they are, included inside it and nowhere else, as their
// words are kept apart in failuredevices.cpp.

#pragma once

// Enumerators read inside FailureCodes::Code, which clang-format can't see from here.
// The last has no comma: failurecode.h puts it after the include, for moc.
// clang-format off
    // E-readers and phones (foundation, services, operations; #71).
    ServerUnstarted,       // {address, the system's reason}
    NoTailnet,             // {}
    SyncNotSetUp,          // {}
    SyncServerUnreachable, // {where, the network's reason}
    SyncServerRefused,     // {where}
    SyncServerAnswered,    // {where, what it said}
    NotAnOpdsFeed,         // {address}
    NoDeviceFolder,        // {folder}
    NothingToSend,         // {book's title}
    NotInLibrary,          // {title, or file name}: a book on an e-reader that isn't in the library (#422)
    SidecarUnreadable,     // {file}: what KOReader keeps of a book can't be read (#422)
    KoboUnreadable,        // {database, the database's reason}: a Kobo's own can't be read (#423)
    NotCopied,             // {where to, the system's reason}
    MailNotSetUp,          // {}
    MailUnreachable,       // {server, the network's reason}
    MailRefused,           // {server, what it said}
    // The port taken when Omabook would serve on it (#177): by another program, or by an Omabook serving already.
    PortTaken,           // {address, port}
    PortTakenBy,         // {address, port, program}
    ServedByWindow,      // {address}
    ServedByService,     // {address}
    ServedByCommand,     // {address}
    ServedByHub,         // {address}: the hub's daemon (#193)
    ServiceUnwritable,   // {path, the system's reason}
    ServiceRefused,      // {what systemctl said}
    NoSystemd,           // {}
    ServiceNotAnswering  // {address}
    // clang-format on
