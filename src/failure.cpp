#include "failure.h"

#include <QCoreApplication>
#include <QMetaEnum>
#include <algorithm>
#include <array>
#include <memory>
#include <span>

#include "failurewords.h"
#include "translator.h"

using namespace Qt::StringLiterals;

namespace {

using FailureWords::counted;
using FailureWords::tr;
using FailureWords::Wording;

// Every code's sentence, by code, but those of the hub (failurewords.h) and of the
// snapshots (failuresnapshots.cpp). %1, %2... are its arguments, in order.
constexpr auto wordings = std::to_array<Wording>({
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
    {Failure::Code::LibraryReadOnly,
     tr("The library in %1 is read-only, and Omabook needs to write to it. Give yourself write permission to the folder and the files in "
        "it (chmod -R u+w), or check that its drive isn't mounted read-only.")},
    {Failure::Code::LibraryDiskFull,
     tr("The disk that holds the library in %1 is full, so Omabook can't use it. Free up space there, then try again.")},
    {Failure::Code::LibraryDamaged,
     tr("The library's database %1 is damaged (%2). Restore the library from a snapshot (omabook snapshot list, then omabook snapshot "
        "restore <id> --to <folder>), or put back a copy of the database from %3, where one is kept before an update changes the "
        "library's format.")},
    {Failure::Code::LibraryUnopened, tr("The library's database %1 can't be opened: %2")},
    {Failure::Code::LibraryUnwritable, tr("The library can't be written: %1")},
    {Failure::Code::BookNeedsTitle, tr("A book needs a title.")},
    {Failure::Code::NotOneBook, tr("%1 couldn't be made into one book.")},
    {Failure::Code::NoBooksInside, tr("There are no books inside %1.")},
    {Failure::Code::NoSuchBook, tr("There is no book %1 in the library.")},
    {Failure::Code::NoSuchCopy, tr("There is no paper copy %1 in the library.")},
    {Failure::Code::NotAYear, tr("“%1” is not a year.")},
    {Failure::Code::CopiesHaveDetails,
     tr("The paper copies of book %1 have details of their own, so they are not removed all at once. Remove each by itself.")},
    {Failure::Code::NoSuchSpot, tr("There is no spot “%1”.")},
    {Failure::Code::WhichSpot, tr("More than one spot is called “%1”: %2. Say which by more of its path.")},
    {Failure::Code::SpotNeedsName, tr("A spot needs a name.")},
    {Failure::Code::SpotThere, tr("There is a spot %1 already.")},
    {Failure::Code::SpotNameIsPath, tr("“%1” is a path: a spot's name has no › or > in it.")},
    {Failure::Code::SpotUnderItself, tr("%1 can't go in %2, which is inside it.")},
    {Failure::Code::SpotIsNoRule,
     tr("A collection's rule goes by the books' own details; spot: is for the search, where your spots count.")},
    {Failure::Code::NoSuchLoan, tr("There is no loan %1, or more than one starts so.")},
    {Failure::Code::NoSuchBorrower, tr("Nothing was lent to anyone called %1.")},
    {Failure::Code::LoanNeedsBorrower, tr("A loan needs the name of who borrows the book.")},
    {Failure::Code::LoanNeedsDay, tr("A loan needs a day, written as 2026-03-10.")},
    {Failure::Code::LoanEnded, tr("The loan %1 to %2 ended on %3.")},
    {Failure::Code::CopyAlreadyLent, tr("Paper copy %1 is lent out already: to %2, since %3.")},
    {Failure::Code::CopyLentOut, tr("Paper copy %1 is lent out to %2, since %3. Removing it keeps the loan, open until it is ended.")},
    {Failure::Code::BookLentOut, tr("“%1” has %n paper copies lent out, the first of them copy %2, to %3 since %4. Removing the book keeps "
                                    "the loans, open until they are ended.",
                                    "", counted)},
    {Failure::Code::BookNotOnPaper, tr("“%1” has no paper copy to lend.")},
    {Failure::Code::AllCopiesLent, tr("Every paper copy of “%1” is lent out.")},
    {Failure::Code::WhichCopyToLend, tr("“%1” has more than one paper copy at home; say which to lend: %2.")},
    {Failure::Code::LentIsNoRule,
     tr("A collection's rule goes by the books' own details; is:lent is for the search, where what you lent counts.")},
    {Failure::Code::NotAnIsbn,
     tr("“%1” is not an ISBN: one has 10 or 13 digits, of which the last is a check on the others. Look for a mistyped digit.")},
    {Failure::Code::IsbnUnknown, tr("No catalog that is on knows a book with the ISBN %1. See omabook plugins for the catalogs.")},
    {Failure::Code::IsbnNotLookedUp, tr("The ISBN %1 could not be looked up: %2")},
    {Failure::Code::NoSuchScan, tr("There is no scan %1 in the library.")},
    {Failure::Code::ScanBroughtNoBooks,
     tr("Scan %1 brought in no books to sort: none of its findings made a paper copy that is still in the library.")},
    {Failure::Code::NoSuchFinding, tr("There is no finding %1 in the library.")},
    {Failure::Code::VideoTooLong, tr("%1 would be read in %2 frames, and a video is read in %3 at most: split it, or pan faster.")},
    {Failure::Code::FindingNotWaiting, tr("Finding %1 does not wait for that answer: it was settled already, or waits for another.")},
    {Failure::Code::NoCamera, tr("There is no camera on this computer for Omabook to use. Plug one in, and try again.")},
    {Failure::Code::IsbnCopyThere, tr("Book %2 already has a paper copy with the ISBN %1: copy %3. Nothing was added.")},
    {Failure::Code::InkNotKept, tr("The ink on page %1 could not be kept.")},
    {Failure::Code::NoSuchCollection, tr("There is no collection called %1.")},
    {Failure::Code::NoSuchYear, tr("There is no year %1.")},
    {Failure::Code::GoalUnknownKind, tr("A goal is of books or of hours, not of “%1”.")},
    {Failure::Code::GoalOutOfRange, tr("A goal is a number from 1 to 100000.")},
    {Failure::Code::LibraryBusy, tr("Another program or task has been writing the library for too long; try again once it is done.")},
    {Failure::Code::GoalNotKept, tr("The goal couldn't be kept; try again.")},
    {Failure::Code::NoMicrophone, tr("There is no microphone.")},
    {Failure::Code::MicrophoneStopped, tr("The microphone stopped giving sound.")},
    {Failure::Code::MicrophoneUnopened, tr("The microphone could not be opened.")},
    {Failure::Code::NoSpeakers, tr("There is nothing to play sound on.")},
    {Failure::Code::SoundUnplayed, tr("The sound could not be played.")},
    {Failure::Code::SpeakersUnopened, tr("The speakers could not be opened.")},
    {Failure::Code::PacketTooLarge, tr("A packet of %1 bytes is more than a page holds.")},
    {Failure::Code::RecordingUnwritten, tr("The recording could not be written: %1")},
    {Failure::Code::SoundFileUnreadable, tr("%1 could not be read: %2")},
    {Failure::Code::OpusDecoderUnstarted, tr("The Opus decoder did not start: %1")},
    {Failure::Code::NotOpus, tr("%1 is no Opus recording.")},
    {Failure::Code::OpusWithoutSound, tr("%1 ends before its sound begins.")},
    {Failure::Code::OpusEncoderUnstarted, tr("The Opus encoder did not start: %1")},
    {Failure::Code::FolderUnmade, tr("The folder for %1 could not be made.")},
    {Failure::Code::SoundFileUnwritten, tr("%1 could not be written: %2")},
    {Failure::Code::RecordingEnded, tr("The recording has ended.")},
    {Failure::Code::SoundUnencoded, tr("The sound could not be encoded: %1")},
    {Failure::Code::NoInk, tr("There is no ink to recognise.")},
    {Failure::Code::RecordingUnreadable, tr("The recording %1 can't be read.")},
    {Failure::Code::RecordingEmpty, tr("The recording %1 is empty.")},
    {Failure::Code::RecognitionCancelled, tr("The recognition was cancelled.")},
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
    {Failure::Code::CatalogAnswerStrange, tr("%1 gave an answer Omabook can't read.")},
    {Failure::Code::HistoryLookupOff, tr("Looking up dates in Wikidata is switched off.")},
    {Failure::Code::HistoryNotKept, tr("What was found could not be kept.")},
    {Failure::Code::HistoryNoCandidate, tr("%1 is not one of what was found for it.")},
    {Failure::Code::HistoryNotLookedUp, tr("Nothing found for it waits for your word.")},
    {Failure::Code::MeaningNoText, tr("The book has no words to index.")},
    {Failure::Code::MeaningCancelled, tr("The indexing was cancelled.")},
    {Failure::Code::NoVisionServer, tr("Handwriting is read by a vision model on your AI server: %1")},
    {Failure::Code::StrokeUnreadable, tr("Stroke %1 can't be read: %2")},
    {Failure::Code::RecognizerUnreachable, tr("%1 can't be reached now (%2).")},
    {Failure::Code::RecognizerBusy, tr("%1 is busy or starting (%2).")},
    {Failure::Code::RecognizerRefusedKey, tr("%1 didn't accept the key; put one in the settings.")},
    {Failure::Code::RecognizerNoSpeech, tr("%1 doesn't transcribe speech.")},
    {Failure::Code::RecognizerNoModel, tr("%1 has no model \"%2\".")},
    {Failure::Code::RecognizerNoVision, tr("The model %1 on %2 can't read pictures; choose one that can for handwriting.")},
    {Failure::Code::RecognizerAnswered, tr("%1 answered: %2")},
    {Failure::Code::RecognizerError, tr("%1 answered with an error (%2).")},
    {Failure::Code::WhisperMissing, tr("whisper.cpp isn't installed on this computer (there is no %1 command).")},
    {Failure::Code::WhisperNoModel,
     tr("whisper.cpp has no model to transcribe with; put a ggml model in ~/.local/share/whisper.cpp/models.")},
    {Failure::Code::WhisperNeedsWav, tr("whisper.cpp reads only WAV recordings, and ffmpeg isn't installed to make one of %1.")},
    {Failure::Code::FfmpegFailed, tr("ffmpeg couldn't read the recording: %1")},
    {Failure::Code::WhisperFailed, tr("whisper.cpp couldn't transcribe the recording: %1")},
    {Failure::Code::WhisperNoTranscript, tr("whisper.cpp wrote no transcript.")},
    {Failure::Code::VoxtypeMissing, tr("voxtype isn't installed on this computer (there is no %1 command).")},
    {Failure::Code::VoxtypeNeedsWav, tr("voxtype reads only WAV recordings, and ffmpeg isn't installed to make one of %1.")},
    {Failure::Code::VoxtypeFailed, tr("voxtype couldn't transcribe the recording: %1")},
    {Failure::Code::DictationBusy, tr("Omabook is already listening for another field. Stop that first.")},
    {Failure::Code::DictationNothingHeard,
     tr("Nothing was heard. Hold the microphone while you speak, or press it once to start and again to stop.")},
    {Failure::Code::VoxtypeDictationFailed, tr("voxtype's dictation couldn't be used: %1")},
    {Failure::Code::NotTranscribed,
     tr("%1 is a recording, and it isn't written out yet. Write it out from its details beside the shelf, and it reads here as text.")},
    {Failure::Code::TranscriptUnwritten, tr("The transcript can't be kept in %1: %2")},
    {Failure::Code::RecordingNeedsFfmpeg, tr("%1 is read with ffmpeg, which isn't installed. Install the ffmpeg package.")},
    {Failure::Code::TranscriptionStopped,
     tr("Writing out the recording stopped. What was written out is kept, and it goes on from there when it is started again.")},
    {Failure::Code::AiOff, tr("AI is turned off in the settings.")},
    {Failure::Code::AiHostedNotAllowed,
     tr("%1 is someone else's computer, and answers come only from your own unless you allow a hosted one for them in the settings.")},
    {Failure::Code::AiQuickHostedNotAllowed,
     tr("%1 is someone else's computer, and quick work is done only by your own unless you allow a hosted one for it in the settings.")},
    {Failure::Code::HostedNotChosen, tr("%1 is someone else's computer, and the plugin asked for your own computers only.")},
    {Failure::Code::NoVoice,
     tr("Nothing on this computer reads aloud: install Piper (piper-tts) and a voice for it (piper-voices-en-us, say), or "
        "speech-dispatcher.")},
    {Failure::Code::PiperMissing, tr("Piper isn't installed on this computer (there is no piper-tts or piper command).")},
    {Failure::Code::PiperNoVoice,
     tr("Piper has no voice to read with; install one (piper-voices-en-us, say) or put a voice's .onnx file in "
        "~/.local/share/piper-voices.")},
    {Failure::Code::DispatcherMissing, tr("speech-dispatcher isn't installed on this computer (there is no spd-say command).")},
    {Failure::Code::VoiceAiOff, tr("The AI is off, so no server is asked to read aloud.")},
    {Failure::Code::VoiceServerHosted,
     tr("%1 is someone else's computer, and a book is read aloud only by your own servers, unless you allow hosted servers for it "
        "in the settings.")},
    {Failure::Code::VoiceServerFailed, tr("%1 couldn't read it aloud (%2).")},
    {Failure::Code::VoiceStopped, tr("%1 stopped reading aloud: %2")},
    {Failure::Code::VoiceUnplayed, tr("The sound couldn't be played: %1")},
    {Failure::Code::VoiceOpenAiNoKey,
     tr("OpenAI's voices need its API key: give it on the AI page, where it is kept in the keyring, or set OPENAI_API_KEY.")},
    {Failure::Code::VoiceModelRetired,
     tr("%1 has retired its speech model %2, so it can't read aloud with it: choose another for text to speech on the AI page.")},
    {Failure::Code::VoiceKeyRefused, tr("%1 didn't accept the API key for reading aloud; give another on the AI page.")},
    {Failure::Code::VoiceNoSound, tr("%1 answered without the sound of what it was to read aloud.")},
    {Failure::Code::NothingToReadAloud, tr("These pages are pictures, so there are no words to read aloud.")},
    {Failure::Code::AiUnreachable, tr("Can't reach the AI server at %1 (%2).")},
    {Failure::Code::AiTimedOut, tr("The AI server at %1 took too long to answer.")},
    {Failure::Code::AiQuickWaits,
     tr("Quick work waits for %1, which can't be reached now; the knowledge graph catches up once it is back.")},
    {Failure::Code::NoFallback,
     tr("There is no fallback to try: none is chosen for this, or it is someone else's computer without its own allowance.")},
    {Failure::Code::AiWantsKey, tr("The AI server at %1 wants a key: put one in the settings.")},
    {Failure::Code::AiRefusedKey, tr("The AI server at %1 didn't accept the key.")},
    {Failure::Code::AnthropicRefusedKey, tr("The Anthropic API didn't accept the key in ANTHROPIC_API_KEY.")},
    {Failure::Code::GeminiNoKey,
     tr("Gemini needs an API key: give it on the AI page, where it is kept in the keyring, or set GEMINI_API_KEY.")},
    {Failure::Code::GeminiRefusedKey, tr("The Gemini API didn't accept the key; give another on the AI page.")},
    {Failure::Code::GeminiNoSound, tr("Gemini answered without the sound of what it was to read aloud.")},
    {Failure::Code::RecordingTooLarge, tr("%1 is too long to send at once: Gemini takes recordings of up to %2 MB.")},
    {Failure::Code::KeyNotKept, tr("The key couldn't be kept: %1")},
    {Failure::Code::KeyNotForgotten, tr("The key can't be taken out of the keyring.")},
    {Failure::Code::AiLimited, tr("The AI server at %1 is busy or past its limit for now: %2")},
    {Failure::Code::AiNoModel, tr("The AI server at %1 has no model \"%2\".")},
    {Failure::Code::AiNoModelSaid, tr("The AI server at %1 has no model \"%2\": %3")},
    {Failure::Code::AiAnswered, tr("The AI server at %1 answered: %2")},
    {Failure::Code::AiError, tr("The AI server at %1 answered with an error (%2).")},
    {Failure::Code::AiDeclined, tr("The model declined to answer this.")},
    {Failure::Code::AiListsNoModels, tr("The AI server at %1 lists no models.")},
    {Failure::Code::AiModelsElsewhere,
     tr("Every model the AI server at %1 lists runs elsewhere; pick one in the settings to send your text there.")},
    {Failure::Code::ModelNotPulled, tr("%1 couldn't be downloaded onto %2: %3")},
    {Failure::Code::ModelSearchUnanswered, tr("%1 didn't answer the search for models (%2).")},
    {Failure::Code::SeeingNoServer,
     tr("Nothing here can see pictures: they are seen by a vision model on your AI server, or one chosen for seeing pictures on the "
        "AI page. %1")},
    {Failure::Code::SeeingHosted,
     tr("%1 is someone else's computer, and a picture goes only to your own servers to be seen, unless you allow a hosted service "
        "for seeing pictures on the AI page.")},
    {Failure::Code::SeeingNoVision, tr("The model %1 on %2 can't see pictures; choose one that can for seeing pictures.")},
    {Failure::Code::SeeingNoPicture, tr("There is no picture to show the model.")},
    {Failure::Code::ModelHosted,
     tr("%1 runs on Ollama's computers, which are someone else's: allow a hosted service for this on the AI page first.")},
    {Failure::Code::NoServerToInstallOn,
     tr("There is no Ollama server to install it on: choose a server for this on the AI page first, or install it there yourself.")},
    {Failure::Code::ModelNotDownloaded, tr("%1 couldn't be downloaded (%2).")},
    {Failure::Code::AiNoCommand, tr("No AI command is set.")},
    {Failure::Code::AiPromptUnwritten, tr("The question can't be written to a temporary file.")},
    {Failure::Code::AiStopped, tr("%1 stopped with an error.")},
    {Failure::Code::AiProgramSaid, tr("%1: %2")},
    {Failure::Code::AiModelRefused, tr("%1 didn't take the model \"%2\": %3")},
    {Failure::Code::AgentReachedForTool,
     tr("Antigravity tried to use one of its tools instead of answering, and Omabook doesn't let it. Asking again usually "
        "works; choosing another AI in the settings always does.")},
    {Failure::Code::AgentNoAnswer, tr("Antigravity gave no answer. Run agy once in a terminal to sign in.")},
    {Failure::Code::AiMainModelReplaced,
     // NOLINTNEXTLINE(modernize-raw-string-literal): bin/i18n and the catalogs read plain literals.
     tr("The model \"%1\", chosen for answers and writing, was refused, so \"%2\" answered instead. Check its name in the settings.")},
    {Failure::Code::AiMainModelToDefault,
     tr("The model \"%1\", chosen for answers and writing, was refused, so the default model answered instead. Check its name in "
        "the settings.")},
    {Failure::Code::AiQuickModelReplaced,
     // NOLINTNEXTLINE(modernize-raw-string-literal): bin/i18n and the catalogs read plain literals.
     tr("The model \"%1\", chosen for reading and parsing, was refused, so \"%2\" answered instead. Check its name in the settings.")},
    {Failure::Code::AiQuickModelToDefault,
     tr("The model \"%1\", chosen for reading and parsing, was refused, so the default model answered instead. Check its name in "
        "the settings.")},
    {Failure::Code::NoThingNumbered, tr("There is no thing %1 in the graph.")},
    {Failure::Code::NotOfKind, tr("%1 is a %2, not a %3.")},
    {Failure::Code::TimelineNoBranch, tr("There is a timeline called %1 already, and it is no branch: call the branch otherwise.")},
    {Failure::Code::BranchOffItself, tr("%1 would branch off itself: %2 is %1 or one of its branches.")},
    {Failure::Code::BranchNotKept, tr("The branch could not be kept.")},
    {Failure::Code::BranchesOffNothing, tr("%1 branches off no timeline.")},
    {Failure::Code::BranchWordNotKept, tr("The word on %1 could not be kept.")},
    {Failure::Code::BranchMadeByBranching,
     tr("A branch branches off a timeline at an event: omabook chronology timeline branch <name> --from <timeline> --at <event>")},
    {Failure::Code::AiAnsweredInstead, tr("Answered by %1: %2 can't be reached now. Omabook goes back to it by itself once it answers.")},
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
    {Failure::Code::LibraryKeptByHub,
     tr("The library in %1 is kept by the hub (omabook hub run, process %2), which alone writes it. Ask the hub, or stop it first.")},
    {Failure::Code::LibraryMissing,
     tr("There is no library in %1 now: is its drive connected, or its share mounted? Nothing was made there. Try again once it is, "
        "or start a new library there with omabook libraries --use \"%1\" --create.")},
    {Failure::Code::LibraryEmpty,
     tr("The library's database %1 is empty, but there was a library here, so no new one was started over it. Put back a copy of the "
        "database from %2, or restore the library from a snapshot (omabook snapshot list, then omabook snapshot restore <id> --to "
        "<folder>). To start a new library here and add the books again, first move %1 somewhere else, with the -wal and -shm files "
        "beside it, then run omabook libraries --use \"%3\" --create.")},
    {Failure::Code::LibraryUnnamed, tr("No folder was given for the library.")},
    {Failure::Code::LibraryNotThere,
     tr("There is no library in %1, and none was made there. Check the folder's name, or add --create to start a new library there.")},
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

// The pattern with %1, %2... replaced by the arguments in one pass, so an
// argument that itself holds a "%1" (a file's name can) stays as it is.
[[nodiscard]] QString filled(const QString &pattern, const QStringList &arguments) {
    QString result;
    result.reserve(pattern.size());
    for (qsizetype i = 0; i < pattern.size(); ++i) {
        const qsizetype number = i + 1 < pattern.size() && pattern.at(i) == '%' ? pattern.at(i + 1).digitValue() : -1;
        if (number < 1 || number > arguments.size()) {
            result += pattern.at(i);
            continue;
        }
        result += arguments.at(number - 1);
        ++i;
    }
    return result;
}

// The sentence of a code, here or in a table of its own; null for one without.
[[nodiscard]] const Wording *wordingOf(Failure::Code code) {
    for (const std::span<const Wording> table :
         {std::span<const Wording>(wordings), std::span<const Wording>(FailureWords::hub), FailureWords::snapshots()})
        if (const auto found = std::ranges::find(table, code, &Wording::code); found != table.end())
            return std::to_address(found);
    return nullptr;
}

} // namespace

QString Failure::codeName() const { return QString::fromLatin1(QMetaEnum::fromType<Code>().valueToKey(static_cast<int>(m_code))); }

std::optional<Failure> Failure::named(const QString &name, const QStringList &arguments) {
    bool known = false;
    const int code = QMetaEnum::fromType<Code>().keyToValue(name.toLatin1().constData(), &known);
    return known ? std::optional(Failure(static_cast<Code>(code), arguments)) : std::nullopt;
}

QString Failure::text() const {
    // Said words are not Omabook's, so there is nothing to translate.
    const Wording *const wording = wordingOf(m_code);
    if (m_code == Code::Said || wording == nullptr)
        return m_arguments.join(' ');
    const int count = static_cast<int>(m_count);
    const QString sentence = QCoreApplication::translate("Failure", wording->text, nullptr, count);
    // Without a translator (the command line, the MCP server) Qt hands back the
    // English source, which is a counted sentence's other form ("1 seconds");
    // the English catalog has its one form too.
    if (m_count >= 0 && sentence == QString::fromUtf8(wording->text).replace(u"%n"_s, QString::number(count)))
        return english();
    return filled(sentence, m_arguments);
}

QString Failure::english() const {
    const Wording *const wording = wordingOf(m_code);
    if (m_code == Code::Said || wording == nullptr)
        return m_arguments.join(' ');
    return filled(Translator::english(wording->text, static_cast<int>(m_count)).replace(u"%n"_s, QString::number(m_count)), m_arguments);
}
