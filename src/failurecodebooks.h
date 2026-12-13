// The codes of Failure for opening a book, asking catalogs and plugins' sources for its details,
// and adding it to the library: the part of FailureCodes::Code (failurecode.h) that they are,
// included inside it and nowhere else, as their words are kept apart in failurebooks.cpp.

#pragma once

// Enumerators read inside FailureCodes::Code, which clang-format can't see from here.
// The last has no comma: failurecode.h puts it after the include, for moc.
// clang-format off
    // Opening a book (formats).
    NoSuchFile,             // {path}
    FileUnreadable,         // {the system's reason}
    FileWithoutText,        // {}
    NoChaptersFound,        // {format, file name}
    UnknownFolder,          // {folder name}
    UnknownFormat,          // {file name}
    FormatOfMissingPlugin,  // {file name, format, plugin's title, plugin's id}
    FormatOfIdlePlugin,     // {file name, format, plugin's title}: installed, and switched off or failing
    OpenedInItsView,        // {file name, format}: its plugin's view opens it, not the reader (#125)
    ReadAfterConverting,    // {format}
    EpubNotAnArchive,       // {}
    EpubProtected,          // {}
    EpubWithoutPackage,     // {}
    EpubWithoutChapters,    // {}
    PdfUnreadable,          // {}
    PdfLocked,              // {}
    PdfWithoutPages,        // {}
    ComicWithoutPictures,   // {}
    FictionBookEmpty,       // {}
    FictionBookWithoutText, // {}
    // Asking a catalog or a plugin's source for a book's details (services).
    CatalogTurnsAway,     // {catalog}
    CatalogUnreachable,   // {catalog, the network's reason}
    CatalogAnswerStrange, // {catalog}: its answer can't be read
    SourceTooSlow,        // {source}, counted: the seconds it was given
    SourceSaid,           // {source, what it said}
    SourceStopped,        // {source}
    ProgramWontStart,     // {source, program}
    NoDetailsFound,       // {source}
    SourceNeedsToken,     // {reading site}
    // Adding books to the library (library).
    NoReadableFile, // {path}
    NotABookFormat, // {file name}
    EmptyBookFile,  // {file name}
    BookRefused,    // {file name, why it is no book} (#226)
    BookUnreadable, // {file name, why it can't be read here}: it was added
    FileCutShort,   // {}
    // What else makes a file no book, or one that can't be read here (#264).
    FileNotItsFormat,        // {}
    FileNotText,             // {}
    DocumentLocked,          // {}
    ComicPicturesUnreadable, // {}
    BookHasFormat,           // {book's number, format name}
    // The file to be replaced stays, as it can't be kept: {path}.
    ReplacedFileNotTrashed,
    FolderNotTrashed,  // {a book's folder}: it can't go to the trash, so the book stays (#285)
    LibraryNotTrashed, // {a library's folder}: it can't go to the trash, so it is left (#285)
    BookFileNotCopied, // {the file, where to in the library}
    BookFileNoRoom,    // {file name}: the library's disk has no room for it (#279)
    LibraryNotWritten, // {}
    BookFileInTheWay   // {a file in the library that is not the book's} (#281)
    // clang-format on
