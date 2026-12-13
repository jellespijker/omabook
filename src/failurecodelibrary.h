// The codes of Failure for a library that can't be opened, its paper copies, spots, loans, scans
// and the reading added up: the part of FailureCodes::Code (failurecode.h) that they are, included
// inside it and nowhere else, as their words are kept apart in failurelibrary.cpp.

#pragma once

// Enumerators read inside FailureCodes::Code, which clang-format can't see from here.
// The last has no comma: failurecode.h puts it after the include, for moc.
// clang-format off
    // A library that can't be opened, and what to do about it (#227).
    LibraryReadOnly,   // {folder}
    LibraryDiskFull,   // {folder}: no room to write it, or to read it (#279)
    LibraryDamaged,    // {database, the database's reason, the folder of its copies}
    LibraryUnopened,   // {database, the database's reason}
    LibraryUnwritable, // {the database's reason}
    LibraryMissing,    // {folder}: one is expected there and isn't (#221)
    LibraryEmpty,      // {database, the folder of its copies, folder}: it is an empty file (#281)
    LibraryUnnamed,    // {}: no folder was given for it (#234)
    LibraryNotThere,   // {folder}: --library names one that holds none (#248)
    BookNeedsTitle,    // {}
    NotOneBook,        // {folder or archive name}
    NoBooksInside,     // {archive name}
    NoSuchBook,        // {book's number}
    NoSuchCopy,        // {paper copy's number}
    NotAYear,          // {what was given}: of a paper copy's edition (#395)
    CopiesHaveDetails, // {book's number}: "no paper copy" said of a book whose copies carry details of their own
    // Spots, where paper copies stand (library, #396).
    NoSuchSpot,    // {what was given for it}
    WhichSpot,     // {what was given for it, the paths of the spots it names}
    SpotNeedsName, // {}
    SpotThere,     // {its path}: every spot a path names is there already
    // Renaming, moving and removing spots, and spot: in a search (#397).
    SpotNameIsPath,  // {the name given}: a name with › or > in it
    SpotUnderItself, // {the spot's path, the path of the spot it was to go in}
    SpotIsNoRule,    // {}: spot: in a collection's rule, which only the search takes
    // Lending paper copies (library, #374).
    NoSuchLoan,        // {what was given for it}: none is called so, or more than one starts so
    NoSuchBorrower,    // {name}
    LoanNeedsBorrower, // {}
    LoanNeedsDay,      // {}
    LoanEnded,         // {loan's id, borrower, the day it ended}
    CopyAlreadyLent,   // {paper copy's number, borrower, the day lent}: lending it is refused
    CopyLentOut,       // {paper copy's number, borrower, the day lent}: removing it is refused
    BookLentOut,       // {book's title, the first lent copy's number, its borrower, the day lent}, counted: the copies out (#404)
    BookNotOnPaper,    // {book's title}: it has no paper copy to lend (operations, #375)
    AllCopiesLent,     // {book's title}
    WhichCopyToLend,   // {book's title, the numbers of its copies at home}
    LentIsNoRule,      // {}: is:lent in a collection's rule, which only the search takes (#406)
    // A book looked up by a bare ISBN (operations, #380).
    NotAnIsbn,       // {what was given}
    IsbnUnknown,     // {the ISBN, 13 digits}: no catalog that is on knows it
    IsbnNotLookedUp, // {the ISBN, 13 digits; what the catalogs that could not answer said}
    IsbnCopyThere,   // {the ISBN, 13 digits; book's number; paper copy's number}: the book has a copy with it
    // A scan's findings settled (library, #398).
    NoSuchScan,         // {scan's number}
    ScanBroughtNoBooks, // {scan's number}: none of its findings made a paper copy that is still there (#386)
    NoSuchFinding,      // {finding's number}
    FindingNotWaiting,  // {finding's number}: it was added or dismissed already
    VideoTooLong,       // {file name, frames it would take, the most a video gives}: refused before any is read (#387)
    InkNotKept,         // {page number, from 1}
    // Books held up to the computer's camera (window, #388).
    NoCamera, // {}: there is no camera, or none that can be used
    // One's reading added up, and the year's goal (library, #68).
    NoSuchCollection, // {name}
    NoSuchYear,       // {year}
    GoalUnknownKind,  // {the word given}
    GoalOutOfRange,   // {}
    LibraryBusy,      // {}
    GoalNotKept       // {}
    // clang-format on
