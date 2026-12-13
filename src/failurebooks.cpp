// The sentences of Failure's codes for opening a book, asking catalogs and plugins' sources for its
// details, and adding it to the library (failurecodebooks.h). %1, %2... are a failure's arguments,
// in order.

#include <array>

#include "failurewords.h"

namespace {

using FailureWords::counted;
using FailureWords::tr;

constexpr auto wordings = std::to_array<FailureWords::Wording>({
    {Failure::Code::NoSuchFile, tr("There is no such file: %1")},
    {Failure::Code::FileUnreadable, tr("The file can't be read: %1")},
    {Failure::Code::FileWithoutText, tr("The file has no text.")},
    {Failure::Code::NoChaptersFound, tr("%1 found no chapters in %2.")},
    {Failure::Code::UnknownFolder, tr("Omabook doesn't know what kind of book the folder %1 is.")},
    {Failure::Code::UnknownFormat, tr("Omabook doesn't know the format of %1.")},
    {Failure::Code::FormatOfMissingPlugin,
     tr("%1 is a %2, which the %3 plugin reads, and it isn't installed here. Install it: omabook plugin add %4")},
    {Failure::Code::OpenedInItsView, tr("%1 is a %2, which its plugin opens in a view of its own rather than the reader.")},
    {Failure::Code::FormatOfIdlePlugin, tr("%1 is a %2, which the %3 plugin opens, and it isn't running. Switch it on under Plugins.")},
    {Failure::Code::ReadAfterConverting, tr("%1 files are read by converting them to EPUB first.")},
    {Failure::Code::EpubNotAnArchive, tr("Not an EPUB: the file is not a readable zip archive.")},
    {Failure::Code::EpubProtected, tr("This book is protected by DRM, so only the app it was bought for can open it.")},
    {Failure::Code::EpubWithoutPackage, tr("Not an EPUB: it has no package document.")},
    {Failure::Code::EpubWithoutChapters, tr("This EPUB lists no chapters to read.")},
    {Failure::Code::PdfUnreadable, tr("Not a PDF, or one too damaged to read.")},
    {Failure::Code::PdfLocked, tr("This PDF needs a password to open.")},
    {Failure::Code::PdfWithoutPages, tr("This PDF has no pages.")},
    {Failure::Code::ComicWithoutPictures, tr("This archive holds no pictures to read as a comic.")},
    {Failure::Code::FictionBookEmpty, tr("The file is empty or holds no FictionBook.")},
    {Failure::Code::FictionBookWithoutText, tr("This FictionBook has no text.")},
    {Failure::Code::CatalogTurnsAway, tr("%1 is turning requests away for now; it allows only so many without an account.")},
    {Failure::Code::CatalogUnreachable, tr("%1 can't be reached: %2")},
    {Failure::Code::SourceTooSlow, tr("%1 didn't answer within %n seconds.", "", counted)},
    {Failure::Code::SourceSaid, tr("%1: %2")},
    {Failure::Code::SourceStopped, tr("%1 stopped with an error.")},
    {Failure::Code::ProgramWontStart, tr("%1 can't be started: %2")},
    {Failure::Code::NoDetailsFound, tr("%1 gave no details for this book.")},
    {Failure::Code::SourceNeedsToken, tr("%1 needs your token to be asked: connect it under Reading Sites.")},
    {Failure::Code::NoReadableFile, tr("There is no readable file at %1")},
    {Failure::Code::NotABookFormat, tr("%1 is not a book format Omabook knows.")},
    {Failure::Code::EmptyBookFile, tr("%1 is empty, so it is no file for a book.")},
    {Failure::Code::BookRefused, tr("%1 was not added: %2")},
    {Failure::Code::BookUnreadable, tr("%1 was added, but it can't be read here: %2")},
    {Failure::Code::FileCutShort, tr("The file is cut short: part of it is missing.")},
    {Failure::Code::FileNotItsFormat, tr("It is not what its name says it is: the file is damaged, or something else.")},
    {Failure::Code::FileNotText, tr("It holds no text that can be read: the file is damaged, or no text file.")},
    {Failure::Code::DocumentLocked,
     tr("It is protected by a password, or is an older Word document under a newer name, so it can't be converted.")},
    {Failure::Code::ComicPicturesUnreadable,
     tr("None of its pictures can be read: they are damaged, or of a kind this computer can't show.")},
    {Failure::Code::BookHasFormat, tr("Book %1 already has another %2 file, and it was left as it is. To replace it, add the file with "
                                      "--replace (\"replace\": true for an "
                                      "agent): the one there goes to the trash.")},
    {Failure::Code::ReplacedFileNotTrashed, tr("%1 can't be moved to the trash, so it was not replaced.")},
    {Failure::Code::FolderNotTrashed,
     tr("%1 can't be moved to the trash (no trash folder can be made there), so nothing was deleted and the book stays in the library. "
        "To delete it for good, delete that folder yourself, then remove the book again.")},
    {Failure::Code::LibraryNotTrashed,
     tr("%1 can't be moved to the trash (no trash folder can be made there), so it was left as it is. Take it off the list instead, or "
        "delete the folder yourself.")},
    {Failure::Code::BookFileNotCopied, tr("%1 can't be copied into the library, to %2")},
    {Failure::Code::BookFileNoRoom,
     tr("There is no room for %1 on the library's disk, which is full. Free up space there, then add it again.")},
    {Failure::Code::LibraryNotWritten, tr("The library can't be written.")},
    {Failure::Code::BookFileInTheWay,
     tr("%1 is there already and isn't this book's file, so nothing was written over it. Move it somewhere else, then try again.")},
    {Failure::Code::CatalogAnswerStrange, tr("%1 gave an answer Omabook can't read.")},
});

} // namespace

std::span<const FailureWords::Wording> FailureWords::books() { return wordings; }
