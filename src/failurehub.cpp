// The sentences of Failure's codes for the hub, the computers linked to it, their syncs with it,
// and what is set on it or a computer (failurecodehub.h). %1, %2... are a failure's arguments, in
// order.

#include <array>

#include "failurewords.h"

namespace {

using FailureWords::tr;

constexpr auto wordings = std::to_array<FailureWords::Wording>({
    {Failure::Code::LibraryKeptByHub,
     tr("The library in %1 is kept by the hub (omabook hub run, process %2), which alone writes it. Ask the hub, or stop it first.")},
    {Failure::Code::DetailsUnreadable, tr("The details can't be read: %1")},
    {Failure::Code::DetailsNotAnObject, tr("The details aren't a JSON object: %1")},
    {Failure::Code::PictureUnreadable, tr("That picture can't be read: %1")},
    {Failure::Code::StatusUnknown, tr("A status is one of to-read, reading, read or none.")},
    {Failure::Code::DetailsAtNotATime, tr("--details-at is a time in seconds since 1970, such as 1767225600.")},
    {Failure::Code::IdentifierUnformed, tr("An identifier is given as scheme=value, such as goodreads=4671, or scheme= to forget it: %1")},
    {Failure::Code::SeriesIndexNotANumber, tr("A book's number in its series is a number from 0, such as 3 or 2.5, not \"%1\".")},
    {Failure::Code::RatingNotStars, tr("A rating is a whole number of stars from 0 to 5, not \"%1\".")},
    {Failure::Code::FinishedNotADay, tr("The day a book was finished is a date such as 2026-03-01, not \"%1\".")},
    {Failure::Code::SectionPastEnd, tr("This book has sections 0 to %1; there is no section %2.")},
    {Failure::Code::HubNotRunning, tr("No hub is running here: nothing answers at %1. Start it with systemctl, or with omabook hub run.")},
    {Failure::Code::HubRunning, tr("A hub is running here already, answering at %1.")},
    {Failure::Code::HubCantListen, tr("The hub can't take requests at %1: %2")},
    {Failure::Code::HubNoLibraries, tr("The hub has no folder for its libraries yet. Choose one: omabook hub run --libraries <folder>")},
    {Failure::Code::HubNoLibraryYet,
     tr("The hub keeps no library yet, so there is nothing to sync with. Make one on the hub with omabook list --library "
        "\"%1/Books\", then restart the hub.")},
    {Failure::Code::HubNoSuchLibrary,
     tr("The hub keeps no library called %1. A new one is made on the hub with omabook list --library <its libraries "
        "folder>/%1, and kept once the hub is restarted.")},
    {Failure::Code::HubLibraryUnnamed, tr("The hub keeps more than one library, so say which one.")},
    {Failure::Code::HubUnknownRequest, tr("The hub takes no request called %1.")},
    {Failure::Code::HubBadRequest, tr("The hub takes each request as one line of JSON: an object that names its request.")},
    {Failure::Code::HubSecretOpen, tr("The secret %1 can be read by others; only the hub's own user may (chmod 600 it).")},
    {Failure::Code::HubSecretUnreadable, tr("The hub can't read the secret %1: %2")},
    {Failure::Code::HubProtocol, tr("The hub speaks protocol %1, and a session starts with its hello.")},
    {Failure::Code::HubOnlySession, tr("This key opens only the hub's session, never %1.")},
    {Failure::Code::HubNotAComputer, tr("This key no longer opens the hub. Link the computer again: omabook hub add")},
    {Failure::Code::HubNotOwner, tr("The hub belongs to someone else: it takes only its owner's computers. If this computer is "
                                    "yours, sync it with one of yours that is linked to the hub (omabook sync <computer>), "
                                    "run omabook hub status <hub> on that one, and link this one again.")},
    {Failure::Code::HubBadSignature, tr("The link isn't signed by the person it names.")},
    {Failure::Code::HubBadKey, tr("That is no ed25519 public key, which is what the hub takes for a computer.")},
    {Failure::Code::HubBadComputerName, tr("%1 can't name a computer: use letters, digits, dots, dashes and underscores.")},
    {Failure::Code::HubNoSuchComputer, tr("No computer called %1 is linked to the hub.")},
    {Failure::Code::HubKeysUnwritable, tr("The hub can't write its computers' keys to %1: %2")},
    {Failure::Code::HubKeyUnmade, tr("This computer's key for its hubs can't be kept in %1: %2")},
    {Failure::Code::HubUnreachable, tr("The hub at %1 can't be reached, or has no Omabook: %2")},
    {Failure::Code::HubNotLinked, tr("This computer isn't linked to the hub at %1. Link it: omabook hub add %1")},
    {Failure::Code::HubSessionEnded, tr("The session with the hub at %1 ended before it answered.")},
    {Failure::Code::HubKeyNotHeld,
     tr("The computer at %1 lets ssh in without this computer's hub key (Tailscale SSH does that), so the key can't be held to "
        "the hub's session there. Turn Tailscale SSH off on the hub (tailscale set --ssh=false), so its sshd answers on the "
        "tailnet, or reach it by an address sshd answers on.")},
    {Failure::Code::HubSyncHubOlder,
     tr("The hub's library %1 is in an older format (%2) than this computer's (%3): update Omabook on the hub, then sync again.")},
    {Failure::Code::HubSyncHubNewer,
     tr("The hub's library %1 is in a newer format (%2) than this computer's (%3): update Omabook on this computer, then sync again.")},
    {Failure::Code::HubSyncUnguarded,
     tr("Omabook on this computer is older than the sync guard, which checks a sync before it writes anything: update Omabook "
        "on this computer, then sync again.")},
    {Failure::Code::HubSyncHubNoPlan,
     tr("Omabook on the hub at %1 is older than the sync guard, and says nothing of what a sync would change there, so nothing "
        "was changed, here or on the hub: update Omabook on the hub, then sync again.")},
    {Failure::Code::HubSyncNotBegun, tr("No sync of this computer's is under way on the hub: begin it again.")},
    {Failure::Code::HubSyncNoComputer, tr("Only a computer linked to the hub syncs with it.")},
    {Failure::Code::HubSyncRefused, tr("In a sync, the hub takes no %1.")},
    {Failure::Code::HubSyncNotGiven, tr("In a sync, the hub gives only its books, their covers and its plugins' files, never %1.")},
    {Failure::Code::RemoteNoFolder, tr("No folder could be made on %1 for what is sent there: %2")},
    {Failure::Code::HubSyncUnwritten, tr("The hub couldn't keep what it was sent: %1. See that its disk has room.")},
    {Failure::Code::HubSyncNoPlace, tr("In a sync, the hub keeps what it is sent only in that sync's own folders, never at %1.")},
    {Failure::Code::HubSyncDryRun, tr("A dry run changes nothing on the hub.")},
    {Failure::Code::HubSyncNotYours,
     tr("In a sync, the hub gives and takes plugins' files only for a library paired with its own: one of your own computers.")},
    {Failure::Code::HubSyncNotPaired,
     tr("The hub's library %1 isn't paired with this computer's library, so nothing was synced, either way: no books, details, change "
        "log or plugins' files. If the two are one library, pair them once: omabook hub sync <hub>:%1 --pair")},
    {Failure::Code::HubWorkCancelled, tr("Stopped before it was done, so nothing of it was kept.")},
    {Failure::Code::HubWorkNoFolder, tr("The hub can't make the folder %1 to work in.")},
    {Failure::Code::HubWorkUnfinished, tr("The graph of %1 wasn't built to its end, so nothing of it was kept.")},
    {Failure::Code::HubDevicesChoice, tr("The hub can't serve phones and e-readers with %1 set to %2.")},
    {Failure::Code::HubPhoneChoice, tr("The hub takes no such choice for a phone's photos: %1")},
    {Failure::Code::HubPhoneNoneWaiting, tr("No photos wait to be read. Take one first.")},
    {Failure::Code::HubPhoneReading, tr("The photos sent before are being read. Send more, and read them when that is done.")},
    {Failure::Code::HubPhoneFull, tr("%1 photos wait already, as many as the hub keeps. Read them first.")},
    {Failure::Code::HubPhoneUnkept, tr("The hub couldn't keep the photo: %1")},
    {Failure::Code::HubWorkChanged, tr("The graph of %1 changed while the hub worked on it, so nothing was kept; it is done again.")},
    {Failure::Code::HubWorkClaimed,
     tr("Another of your hubs took up the graph of %1 meanwhile, so nothing of this hub's was kept: the graph comes from that one.")},
    {Failure::Code::HubStoreRefused, tr("The hub keeps only the files of snapshots it was sent, never %1.")},
    {Failure::Code::HubStoreUnwritable, tr("The hub can't keep the snapshots' file %1: %2")},
    {Failure::Code::HubBadObserverKey,
     tr("That is no observer's key: give one ed25519 public key as its type and its Base64 alone, ssh-ed25519 AAAA...")},
    {Failure::Code::HubKeyHasRole,
     tr("That key has a role on the hub already, as a computer's, an observer's or one of your own keys there, and a key has "
        "only one: use a key of its own.")},
    {Failure::Code::HubNoSuchObserver, tr("The hub has no observer %1.")},
    {Failure::Code::HubTooManyObservers, tr("The hub takes at most %1 observers: remove one first.")},
    {Failure::Code::HubObserversUnread,
     tr("The hub can't read its list of observers in %1, so it changes none. Repair or restore the file; or remove it, and the "
        "lines in authorized_keys that run hub observe, and add them again.")},
    {Failure::Code::HubWorkNoCopy, tr("The hub couldn't make or open its copy of the library %1 to work on: %2")},
    {Failure::Code::HubNoObservers, tr("Omabook on the hub at %1 has no observers: update Omabook on the hub.")},
    {Failure::Code::HubNoSuchStore, tr("The hub keeps no snapshots called %1.")},
    {Failure::Code::HubStoreUnremoved, tr("The hub couldn't remove all of the snapshots it keeps as %1.")},
    {Failure::Code::HubNoStores, tr("Omabook on the hub at %1 can't list the snapshots it keeps: update Omabook on the hub.")},
    {Failure::Code::HubNoneLinked, tr("This computer is linked to no hub. Link it: omabook hub add <host>")},
    {Failure::Code::HubWhichOne, tr("This computer is linked to more than one hub: name one.")},
    {Failure::Code::HubAiField, tr("The hub doesn't take %1 as it was given in a change to its AI, so nothing was changed.")},
    {Failure::Code::HubAiAddress,
     tr("The hub takes an AI server's address only as an http or https address with a host, with no user name, password or query, "
        "and not a link-local one.")},
    {Failure::Code::HubChangeUnrecorded, tr("The hub can't record which computer made this change in %1, so nothing was changed.")},
    {Failure::Code::HubTooOld, tr("Omabook on the hub at %1 can't do this from here yet: update Omabook on the hub.")},
    {Failure::Code::HubSetField, tr("The hub doesn't take %1 as it was given, so nothing was changed.")},
    {Failure::Code::HubLibraryName, tr("%1 can't name a library on the hub: use letters, digits, spaces, dashes and underscores.")},
    {Failure::Code::HubLibraryExists, tr("The hub has a library called %1 already.")},
    {Failure::Code::HubLibraryNotMade, tr("The hub couldn't make the library %1: %2")},
    {Failure::Code::HubLibraryNotAside, tr("The hub has no library called %1 set aside.")},
    {Failure::Code::HubDestinationOutside,
     tr("On the hub's own disks, its snapshots go only to a folder in %1, where the hub's second disk is.")},
    {Failure::Code::HubFixReach,
     tr("Check that the AI server is running and that the hub can reach it at the address set for its AI (AI… in the Hubs panel, or "
        "omabook hub ai): inside a container, localhost is the container itself.")},
    {Failure::Code::HubFixKey, tr("Give the hub a key its AI server accepts: AI… in the Hubs panel, or omabook hub ai set --read-key.")},
    {Failure::Code::HubFixModel,
     tr("Choose a model its AI server has, and that can answer with the JSON asked for: AI… in the Hubs panel, or omabook hub ai.")},
    {Failure::Code::HubFixLimit, tr("Wait until the AI service takes requests again, or see to its quota.")},
    {Failure::Code::HubFixAi, tr("Test the hub's AI (AI… in the Hubs panel, or omabook hub ai test); the hub's log says more.")},
    {Failure::Code::HubFixDisk, tr("See that the hub's disk has room and that its state folder can be written.")},
});

} // namespace

std::span<const FailureWords::Wording> FailureWords::hub() { return wordings; }
