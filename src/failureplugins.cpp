// The sentences of Failure's codes for Calibre's libraries, plugins and their files, a library's
// upgrade and the settings file (failurecodeplugins.h). %1, %2... are a failure's arguments, in
// order.

#include <array>

#include "failurewords.h"

namespace {

using FailureWords::tr;

constexpr auto wordings = std::to_array<FailureWords::Wording>({
    {Failure::Code::CalibreBookEmpty, tr("%1 was not imported: Calibre has no file for it.")},
    {Failure::Code::CalibreBookUnusable, tr("%1 was not imported: none of its files can be taken.")},
    {Failure::Code::CalibreBookFailed, tr("%1 was not imported: %2")},
    {Failure::Code::CalibreFileMissing, tr("%1: there is no file at %2")},
    {Failure::Code::CalibreFileUnreadable, tr("%1: the file %2 can't be read.")},
    {Failure::Code::CalibreFileUnsupported, tr("%1: %2 is in a format Omabook doesn't take.")},
    {Failure::Code::CalibreFileNotCopied, tr("%1: %2 was not copied, as the book here has another file of that format.")},
    {Failure::Code::CalibreCoverUnread, tr("%1: its cover can't be read from %2")},
    {Failure::Code::CalibreSameBook, tr("%1 has a file in common with %2, so they are one book here, with the reading of %2.")},
    {Failure::Code::CalibreFilesUnread, tr("The files of the Calibre library can't be read: %1")},
    {Failure::Code::CalibreReadPartly, tr("Not all of the Calibre library can be read: %1")},
    {Failure::Code::CalibreTableUnread,
     tr("Part of the Calibre library can't be read (its table %1), so what that holds didn't come across: %2")},
    {Failure::Code::RestoreThingNotFound, tr("The snapshot holds no %1.")},
    {Failure::Code::RestoreThingAmbiguous, tr("More than one notebook is called %1: name it by its id.")},
    {Failure::Code::SyncDeviceOurs,
     tr("The library on %1 has this library's device id: one of the two is a copy of the other, and the two would write as one "
        "computer. Nothing was synced. Give the copy a device id of its own, there or here: omabook identity --new-device")},
    {Failure::Code::SyncDeviceTaken,
     tr("The library on %1 has the device id of %2, another of your computers: one is a copy of the other, and the two would write as "
        "one computer. Nothing was synced. Give the copy a device id of its own, on it: omabook identity --new-device")},
    {Failure::Code::PluginFilesNotOwn,
     tr("Plugins' files were not carried: %1 is not one of your own computers, and they go only to those.")},
    {Failure::Code::PluginFileNotEmptiedHere,
     tr("%1 of the plugin %2 was not emptied here: it is kept as it is, and goes on at the next sync.")},
    {Failure::Code::PluginFileNotEmptiedThere,
     tr("%1 of the plugin %2 was not emptied on %3: it is kept as it is, and goes on at the next sync.")},
    {Failure::Code::UpgradeNotSnapshot,
     tr("The library needs bringing up to date, but no moment snapshot of it could be taken first, so it was left alone: %1")},
    {Failure::Code::SettingsFileMistaken, tr("%1 can't be read: line %2, %3. It is left as it is, and nothing is written to it.")},
    {Failure::Code::SettingsFileNotObject,
     tr("%1 can't be read: it isn't a JSON object. It is left as it is, and nothing is written to it.")},
    {Failure::Code::SettingsFileUnopened, tr("%1 can't be read: %2. It is left as it is, and nothing is written to it.")},
    {Failure::Code::PluginNotSwitchedOn, tr("%1 was not switched on, as it can't load: %2")},
    {Failure::Code::PluginNotSwitchable, tr("There is no plugin %1 that can be turned on or off.")},
    {Failure::Code::PluginWaitsForApproval,
     tr("%1 stays off until the person approves what it asks to use: %2. They can approve it in the plugin manager, or with: "
        "omabook plugin enable %1 --yes")},
    {Failure::Code::PluginNotInstalled, tr("It was not installed, as it can't load: %1")},
    {Failure::Code::PluginNameAPath, tr("Its plugin.json names it \"%1\", which is written as a path, not as a name.")},
    {Failure::Code::PluginMayNotReadFiles, tr("A plugin reads files only with the files permission.")},
    {Failure::Code::PluginPathOutside, tr("\"%1\" is outside the plugin's folder.")},
    {Failure::Code::PluginFileMissing, tr("There is no file \"%1\".")},
    {Failure::Code::PluginFileNotHeld, tr("That is no file the person picked that is still held.")},
    {Failure::Code::PluginPdfOnlyOwnQml, tr("Only the QML of a script plugin that is switched on reads a PDF.")},
    {Failure::Code::PluginNotThere, tr("There is no plugin %1 in %2.")},
    {Failure::Code::ScratchUnmade, tr("A throwaway place to try the plugin in can't be made: %1")},
    {Failure::Code::ExamplesUnreadable, tr("There are no examples to run: %1 can't be read.")},
    {Failure::Code::ExamplesNotAList, tr("tests.json should be a list of at least one case, each with a name, a run and an expect.")},
    {Failure::Code::ExampleIncomplete, tr("Case %1 of tests.json is no object with a name, a run and an expect.")},
    {Failure::Code::ExampleUnknownKey, tr("Case %1 of tests.json has \"%2\"; a case has a name, a run, arguments and an expect.")},
    {Failure::Code::ExampleNameTwice, tr("tests.json has two cases called \"%1\".")},
});

} // namespace

std::span<const FailureWords::Wording> FailureWords::plugins() { return wordings; }
