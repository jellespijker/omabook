// The codes of Failure for spaces and others' annotations, a book found by what it means, its style
// and events, and its details written into its EPUB: the part of FailureCodes::Code (failurecode.h)
// that they are, included inside it and nowhere else, as their words are kept apart in
// failuremeaning.cpp.

#pragma once

// Enumerators read inside FailureCodes::Code, which clang-format can't see from here.
// The last has no comma: failurecode.h puts it after the include, for moc.
// clang-format off
    // Spaces and others' annotations (library, operations; #85).
    NoSuchSpace,            // {the name or id asked for}
    SpaceNameTaken,         // {the name asked for}
    PartNotSwitched,        // {the part asked for, the parts that are switched}
    UnknownPart,            // {the option, the parts it takes, the part asked for}
    OnlyOwnerSwitches,      // {the space's name}
    NoSuchAnnotation,       // {the annotation asked for}
    AnnotationWithoutWords, // {}
    NoSuchThing,            // {the thing asked for}
    FactNotKept,            // {}
    NotAName,               // {the longest a name may be, in characters} (#124)
    NotKeptPrivate,         // {book's title}: no plugin keeps its kind private (#127)
    PrivateKindUnsaid,      // {the plugin, its manifest or folder}: what it keeps private couldn't be noted (#335)
    PluginsUnlisted,        // {the plugin folder}
    // A book's text found by what it means (services, operations; #72).
    MeaningHosted,      // {where}: someone else's computer, and hosted servers aren't allowed for it
    MeaningNoVectors,   // {where, model}: it answered without the embeddings asked for
    MeaningNotIndexed,  // {}: no book asked about is indexed by meaning
    StyleNoText,        // {}: the book has no words to measure
    StyleNotKept,       // {}
    AnswerUnread,       // {section}: the model's answer wasn't the JSON asked for
    StyleDescribeLater, // {why}: the graph was built, some chapters weren't described (#342)
    // Why a book is left out of bringing it up to date (AiUpdate, #318).
    AiUpdateUpToDate, // {}
    AiUpdateAhead,    // {}: what is behind lies past the reader's place
    AiUpdateNoFile,   // {}
    // Dating real events from Wikidata (#321).
    HistoryLookupOff,   // {}
    HistoryNotKept,     // {}
    HistoryNoCandidate, // {the id asked for}
    HistoryNotLookedUp, // {}
    MeaningNoText,      // {}: the book has no words to index
    MeaningCancelled,   // {}
    // A book's details written into its EPUB (formats, library; #74).
    ZipUnchangeable,       // {}
    EpubPackageUnwritable, // {}
    WrittenEpubUnlike,     // {}
    DetailsNeedEpub,       // {}
    BookFileUnwritable,    // {path, the system's reason}
    NoOriginalKept         // {}
    // clang-format on
