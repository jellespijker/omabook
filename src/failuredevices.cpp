// The sentences of Failure's codes for e-readers and phones, and the port Omabook serves on
// (failurecodedevices.h). %1, %2... are a failure's arguments, in order.

#include <array>

#include "failurewords.h"

namespace {

using FailureWords::tr;

constexpr auto wordings = std::to_array<FailureWords::Wording>({
    {Failure::Code::ServerUnstarted, tr("Omabook can't listen for e-readers and phones on %1: %2")},
    {Failure::Code::NoTailnet, tr("This computer isn't on a tailnet, so there is no address there to listen on. Start Tailscale, or choose "
                                  "another place to listen.")},
    {Failure::Code::SyncNotSetUp,
     tr("Set up the KOReader sync server first: its address, your name and your password, in Phones and e-readers.")},
    {Failure::Code::SyncServerUnreachable, tr("The KOReader sync server %1 can't be reached: %2")},
    {Failure::Code::SyncServerRefused, tr("The KOReader sync server %1 doesn't know that name and password.")},
    {Failure::Code::SyncServerAnswered, tr("The KOReader sync server %1 said: %2")},
    {Failure::Code::NotAnOpdsFeed, tr("%1 is not an OPDS catalog.")},
    {Failure::Code::NoDeviceFolder,
     tr("There is no e-reader at \"%1\": connect it, and choose the folder it is mounted at in Phones and e-readers.")},
    {Failure::Code::NothingToSend, tr("%1 has no file to send.")},
    {Failure::Code::NotInLibrary, tr("%1 is on the e-reader but not in the library, so nothing of it was taken.")},
    {Failure::Code::SidecarUnreadable, tr("What KOReader keeps in %1 can't be read.")},
    {Failure::Code::KoboUnreadable, tr("What the Kobo keeps of its books, in %1, can't be read: %2")},
    {Failure::Code::NotCopied, tr("The book couldn't be copied to %1: %2")},
    {Failure::Code::MailNotSetUp,
     tr("Set up sending by mail first: the Kindle's address, your mail server and the address you send from, in Phones and e-readers.")},
    {Failure::Code::MailUnreachable, tr("The mail server %1 can't be reached: %2")},
    {Failure::Code::MailRefused, tr("The mail server %1 turned the book away: %2")},
    {Failure::Code::PortTaken, tr("Another program is using port %2 on %1, so Omabook can't serve there. Choose another port.")},
    {Failure::Code::PortTakenBy, tr("%3 is using port %2 on %1, so Omabook can't serve there. Choose another port, or stop %3.")},
    {Failure::Code::ServedByWindow, tr("The Omabook window is serving the library already, at %1.")},
    {Failure::Code::ServedByService, tr("Omabook's background service is serving the library already, at %1.")},
    {Failure::Code::ServedByCommand, tr("omabook serve, in a terminal, is serving the library already, at %1.")},
    {Failure::Code::ServedByHub, tr("The hub is serving its library already, at %1.")},
    {Failure::Code::ServiceUnwritable, tr("Omabook can't write its background service to %1: %2")},
    {Failure::Code::ServiceRefused, tr("systemd wouldn't run Omabook's background service: %1")},
    {Failure::Code::NoSystemd, tr("There is no systemd here (systemctl) to run Omabook's background service.")},
    {Failure::Code::ServiceNotAnswering,
     tr("Omabook's background service isn't answering at %1. Its log: journalctl --user -u omabook-serve")},
});

} // namespace

std::span<const FailureWords::Wording> FailureWords::devices() { return wordings; }
