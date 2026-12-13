// The sentences of Failure's codes for spaces and others' annotations, a book found by what it
// means, its style and events, and its details written into its EPUB (failurecodemeaning.h). %1,
// %2... are a failure's arguments, in order.

#include <array>

#include "failurewords.h"

namespace {

using FailureWords::tr;

constexpr auto wordings = std::to_array<FailureWords::Wording>({
    {Failure::Code::MeaningHosted,
     tr("%1 is someone else's computer, and a book's text goes only to your own servers to be indexed by its meaning, unless you allow "
        "hosted servers for it in the settings.")},
    {Failure::Code::MeaningNoVectors, tr("%1 made no embeddings with %2; is it an embedding model, such as nomic-embed-text?")},
    {Failure::Code::MeaningNotIndexed, tr("The book isn't indexed by its meaning yet.")},
    {Failure::Code::StyleNoText, tr("The book has no words to measure how it is written.")},
    {Failure::Code::StyleNotKept, tr("The book's style could not be kept.")},
    {Failure::Code::AnswerUnread, tr("The model's answer for part %1 was not the JSON asked for, so that part was passed over.")},
    {Failure::Code::StyleDescribeLater, tr("Some chapters weren't described; the next build of the graph asks again: %1")},
    {Failure::Code::AiUpdateUpToDate, tr("It is up to date.")},
    {Failure::Code::AiUpdateAhead, tr("Nothing past the place you read to is sent: read on to bring the rest up to date.")},
    {Failure::Code::AiUpdateNoFile, tr("It has no file to read from.")},
    {Failure::Code::HistoryLookupOff, tr("Looking up dates in Wikidata is switched off.")},
    {Failure::Code::HistoryNotKept, tr("What was found could not be kept.")},
    {Failure::Code::HistoryNoCandidate, tr("%1 is not one of what was found for it.")},
    {Failure::Code::HistoryNotLookedUp, tr("Nothing found for it waits for your word.")},
    {Failure::Code::MeaningNoText, tr("The book has no words to index.")},
    {Failure::Code::MeaningCancelled, tr("The indexing was cancelled.")},
    {Failure::Code::NoSuchSpace, tr("This library shares or publishes no space called %1 (omabook spaces lists them).")},
    {Failure::Code::SpaceNameTaken, tr("More than one space goes by %1; name one by its id (omabook spaces lists them).")},
    {Failure::Code::PartNotSwitched, tr("%1 is no part of a space that is switched on and off: %2.")},
    {Failure::Code::UnknownPart, tr("%1 takes %2, and \"%3\" is none of them.")},
    {Failure::Code::OnlyOwnerSwitches, tr("Only the owner of %1 switches what it holds, and you follow it.")},
    {Failure::Code::NoSuchAnnotation, tr("There is no annotation %1, of yours or in an annotation layer.")},
    {Failure::Code::AnnotationWithoutWords, tr("Only a margin note or a highlight with words becomes a fact.")},
    {Failure::Code::NoSuchThing, tr("There is no thing %1 in the book's graph; give a kind to make it.")},
    {Failure::Code::FactNotKept, tr("The words could not be kept as a fact.")},
    {Failure::Code::NotAName, tr("A name to go by in a space is one line of at most %1 characters.")},
    {Failure::Code::NotKeptPrivate, tr("%1 is not a book a plugin keeps private, so it goes into the spaces it is in already.")},
    {Failure::Code::PrivateKindUnsaid,
     tr("What the plugin %1 keeps private couldn't be noted in this library, so nothing is synced until it can be: see to %2")},
    {Failure::Code::PluginsUnlisted,
     tr("The plugins in %1 can't be looked through, so what they keep private isn't known, and nothing is synced until they can be.")},
    {Failure::Code::ZipUnchangeable,
     tr("The book's file is a zip Omabook can't change in place: one in parts, a zip64, or a damaged one.")},
    {Failure::Code::EpubPackageUnwritable,
     tr("The details can't be written into this EPUB: its package document is not one Omabook can change.")},
    {Failure::Code::WrittenEpubUnlike,
     tr("The EPUB with the details written into it didn't read back as it should, so the book's file was left as it was.")},
    {Failure::Code::DetailsNeedEpub, tr("Details are written into a book's EPUB, and this book has none.")},
    {Failure::Code::BookFileUnwritable, tr("%1 can't be written. %2")},
    {Failure::Code::NoOriginalKept,
     tr("There is no original of this book's file to put back: its details were never written into it here.")},
});

} // namespace

std::span<const FailureWords::Wording> FailureWords::meaning() { return wordings; }
