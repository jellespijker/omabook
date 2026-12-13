// The codes of Failure for Calibre's libraries, plugins and their files, a library's upgrade and
// the settings file: the part of FailureCodes::Code (failurecode.h) that they are, included inside
// it and nowhere else, as their words are kept apart in failureplugins.cpp.

#pragma once

// Enumerators read inside FailureCodes::Code, which clang-format can't see from here.
// The last has no comma: failurecode.h puts it after the include, for moc.
// clang-format off
    // What of a Calibre library didn't come across, and why (#224); {book} is its title and author.
    CalibreBookEmpty,       // {book}
    CalibreBookUnusable,    // {book}: none of its files can be taken
    CalibreBookFailed,      // {book, why}
    CalibreFileMissing,     // {book, path}
    CalibreFileUnreadable,  // {book, path}
    CalibreFileUnsupported, // {book, path}
    CalibreFileNotCopied,   // {book, path}: the book here has another file of that format
    CalibreCoverUnread,     // {book, path}
    CalibreSameBook,        // {book, the one it is here as}
    CalibreFilesUnread,     // {the database's reason}: no list of the books' files
    CalibreReadPartly,      // {the database's reason}
    CalibreTableUnread,     // {the table's name, the database's reason} (#277)
    // A plugin's thing put back from a snapshot, and a library's device id its own (#209).
    RestoreThingNotFound,  // {notebook or page}
    RestoreThingAmbiguous, // {title}
    SyncDeviceOurs,        // {computer}: it has this library's device id
    SyncDeviceTaken,       // {computer, the computer known here by that id}
    // Plugins' files at a sync, with a hub too (#212).
    PluginFilesNotOwn,         // {computer}: not one of one's own computers, to which alone they go
    PluginFileNotEmptiedHere,  // {path, plugin}: the log says it holds nothing, and here it holds something
    PluginFileNotEmptiedThere, // {path, plugin, computer}: the same there
    // A library left in its older format without its moment snapshot (#208).
    UpgradeNotSnapshot, // {why the snapshot couldn't be taken}
    // Settings kept in a file that can't be read, which is left alone (foundation, #222):
    // {path, line, what is wrong there}, {path}, and {path, the system's reason}.
    SettingsFileMistaken,
    SettingsFileNotObject,
    SettingsFileUnopened,
    // A script plugin that can't load is neither installed nor switched on (#289).
    PluginNotSwitchedOn,    // {the plugin, why it can't load}
    PluginNotSwitchable,    // {the plugin's id}
    PluginWaitsForApproval, // {the plugin's name, the permissions it waits for}
    PluginNotInstalled,     // {why it can't load}
    PluginNameAPath,        // {the name its plugin.json gives}
    // A file a script plugin asks to read a PDF from (#304), in omabook.pdf and PdfPage.
    PluginMayNotReadFiles, // {}: it lacks the files permission
    PluginPathOutside,     // {path}
    PluginFileMissing,     // {path}
    PluginFileNotHeld,     // {}: a picked file's handle that is gone
    PluginPdfOnlyOwnQml,   // {}
    // Trying a plugin out (#314, #315): a throwaway place for it, and the examples in its tests.json.
    PluginNotThere,     // {the plugin, the plugin folder}
    ScratchUnmade,      // {why}
    ExamplesUnreadable, // {the file}
    ExamplesNotAList,   // {}
    ExampleIncomplete,  // {which case, from 1}
    ExampleUnknownKey,  // {which case, the key}
    ExampleNameTwice    // {the name}
    // clang-format on
