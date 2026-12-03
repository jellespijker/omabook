#pragma once

#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <cstdint>
#include <qobjectdefs.h>
#include <utility>

// Why something the layers below the front ends were asked couldn't be done,
// as a code and the words that fill it in (a file's name, a catalog's, the
// system's own reason), never as a sentence (ADR 0005). It is worded where it
// is shown, by text(): in the desktop's language in the window, which installs
// the translator, and in English on the command line and to MCP clients, which
// don't. The sentences are in failure.cpp and the catalogs (src/i18n), so a
// new code is a row there and in the five catalogs.
class Failure {
    Q_GADGET

public:
    enum class Code : std::uint16_t {
        // Words from elsewhere (a plugin, a server, a program), passed on as they were said: {words}.
        Said,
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
        BookFileInTheWay,  // {a file in the library that is not the book's} (#281)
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
        InkNotKept,      // {page number, from 1}
        // One's reading added up, and the year's goal (library, #68).
        NoSuchCollection, // {name}
        NoSuchYear,       // {year}
        GoalUnknownKind,  // {the word given}
        GoalOutOfRange,   // {}
        LibraryBusy,      // {}
        GoalNotKept,      // {}
        // Recording and playing sound (foundation, services).
        NoMicrophone,         // {}
        MicrophoneStopped,    // {}
        MicrophoneUnopened,   // {}
        NoSpeakers,           // {}
        SoundUnplayed,        // {}
        SpeakersUnopened,     // {}
        PacketTooLarge,       // {bytes}
        RecordingUnwritten,   // {the system's reason}
        SoundFileUnreadable,  // {path, the system's reason}
        OpusDecoderUnstarted, // {Opus's reason}
        NotOpus,              // {path}
        OpusWithoutSound,     // {path}
        OpusEncoderUnstarted, // {Opus's reason}
        FolderUnmade,         // {path}
        SoundFileUnwritten,   // {path, the system's reason}
        RecordingEnded,       // {}
        SoundUnencoded,       // {Opus's reason}
        // Recognising handwriting and speech (services); "where" is a recognizer's own words.
        NoInk,                 // {}
        RecordingUnreadable,   // {recording}
        RecordingEmpty,        // {recording}
        RecognitionCancelled,  // {}
        NoVisionServer,        // {the AI server's reason}
        StrokeUnreadable,      // {its number, the reason}
        RecognizerUnreachable, // {where, the network's reason}
        RecognizerBusy,        // {where, HTTP status}
        RecognizerRefusedKey,  // {where}
        RecognizerNoSpeech,    // {where}
        RecognizerNoModel,     // {where, model}
        RecognizerNoVision,    // {model, where}
        RecognizerAnswered,    // {where, what it said}
        RecognizerError,       // {where, HTTP status}
        WhisperMissing,        // {program}
        WhisperNoModel,        // {}
        WhisperNeedsWav,       // {file name}
        FfmpegFailed,          // {what it said}
        WhisperFailed,         // {what it said}
        WhisperNoTranscript,   // {}
        VoxtypeMissing,        // {program}
        VoxtypeNeedsWav,       // {file name}
        VoxtypeFailed,         // {what it said}
        // Dictating into a field (services, #148).
        DictationBusy,          // {}: another field is listened for
        DictationNothingHeard,  // {}
        VoxtypeDictationFailed, // {what it said}
        // Writing recordings out (formats, services; #151).
        NotTranscribed,       // {file name}: a recording in the library, not written out yet
        TranscriptUnwritten,  // {path, the system's reason}
        RecordingNeedsFfmpeg, // {file name}: neither a WAV nor an Opus recording, and no ffmpeg to read it
        TranscriptionStopped, // {}: stopped; what was written out is kept
        // Reading a book aloud (services; #73); "name" is the engine's, "where" a server's address.
        NoVoice,            // {}: neither Piper with a voice nor speech-dispatcher is installed
        PiperMissing,       // {}
        PiperNoVoice,       // {}
        DispatcherMissing,  // {}
        VoiceAiOff,         // {}: the AI is off, so no server is asked
        VoiceServerHosted,  // {where}: someone else's computer, and hosted servers aren't allowed for it
        VoiceServerFailed,  // {where, HTTP status or the network's reason}
        VoiceStopped,       // {name, what it said}
        VoiceUnplayed,      // {the player's reason}
        VoiceOpenAiNoKey,   // {}: OpenAI's voices, and no key for it (#147)
        VoiceModelRetired,  // {where, model}: the server retired the model, and there is none to fall back to (#162)
        VoiceKeyRefused,    // {where}: the server didn't accept the key (OpenAI's Realtime API, #169)
        VoiceNoSound,       // {where}: it answered a sentence to read aloud without its sound (#169)
        NothingToReadAloud, // {}: pages of pictures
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
        NoOriginalKept,        // {}
        // E-readers and phones (foundation, services, operations; #71).
        ServerUnstarted,       // {address, the system's reason}
        NoTailnet,             // {}
        SyncNotSetUp,          // {}
        SyncServerUnreachable, // {where, the network's reason}
        SyncServerRefused,     // {where}
        SyncServerAnswered,    // {where, what it said}
        NotAnOpdsFeed,         // {address}
        NoDeviceFolder,        // {folder}
        NothingToSend,         // {book's title}
        NotCopied,             // {where to, the system's reason}
        MailNotSetUp,          // {}
        MailUnreachable,       // {server, the network's reason}
        MailRefused,           // {server, what it said}
        // The port taken when Omabook would serve on it (#177): by another program, or by an Omabook serving already.
        PortTaken,           // {address, port}
        PortTakenBy,         // {address, port, program}
        ServedByWindow,      // {address}
        ServedByService,     // {address}
        ServedByCommand,     // {address}
        ServedByHub,         // {address}: the hub's daemon (#193)
        ServiceUnwritable,   // {path, the system's reason}
        ServiceRefused,      // {what systemctl said}
        NoSystemd,           // {}
        ServiceNotAnswering, // {address}
        // The hub (#179): the libraries it keeps, alone, and the requests it takes over its socket.
        LibraryKeptByHub,    // {folder, the daemon's process}
        HubNotRunning,       // {socket}
        HubRunning,          // {socket}
        HubCantListen,       // {socket, the system's reason}
        HubNoLibraries,      // {}: no folder chosen for its libraries yet
        HubNoLibraryYet,     // {the hub's folder of libraries}
        HubNoSuchLibrary,    // {name}
        HubLibraryUnnamed,   // {}: it keeps more than one, and the request named none
        HubUnknownRequest,   // {request}
        HubBadRequest,       // {}
        HubSecretOpen,       // {file}: others may read it
        HubSecretUnreadable, // {file, the system's reason}
        // A person's computers linked to their hub (#180, ADR 0012).
        HubProtocol,        // {the protocol it speaks}: no hello in it first
        HubOnlySession,     // {the command the client asked for}
        HubNotAComputer,    // {}: the key isn't linked
        HubNotOwner,        // {}: the computer isn't its owner's
        HubBadSignature,    // {}
        HubBadKey,          // {}
        HubBadComputerName, // {name}
        HubNoSuchComputer,  // {name}
        HubKeysUnwritable,  // {file, the system's reason}
        HubKeyUnmade,       // {file, the system's reason}
        HubUnreachable,     // {host, what ssh said}
        HubNotLinked,       // {host}
        // A computer's sync with its hub (#188, ADR 0011).
        HubSessionEnded,     // {host}: ssh didn't start, or the session ended before it answered
        HubKeyNotHeld,       // {host}: ssh lets in without the hub's key, so nothing holds it to the session (#252)
        HubSyncHubOlder,     // {library, its format there, this computer's}: Omabook on the hub is to be updated
        HubSyncHubNewer,     // {library, its format there, this computer's}: Omabook on this computer is to be updated
        HubSyncUnguarded,    // {}: Omabook on the computer is from before the sync guard (#187, #211)
        HubSyncHubNoPlan,    // {host}: Omabook on the hub sends no plan for the sync guard (#211)
        HubSyncNotBegun,     // {}: no sync of this computer's is under way on the hub
        HubSyncNoComputer,   // {}: asked by no computer's key
        HubSyncRefused,      // {what was asked}
        HubSyncNotGiven,     // {file}: not a file of the library's books, nor a plugin's file kept for it
        RemoteNoFolder,      // {computer, what it said}
        HubSyncUnwritten,    // {the system's reason}
        HubSyncNoPlace,      // {where}: not in the sync's own folders
        HubSyncDryRun,       // {}: a dry run writes nothing
        HubSyncNotYours,     // {}: plugins' files, for a library not one of the hub library's own computers (#212)
        HubSyncNotPaired,    // {library}: the computer's library isn't paired with the hub's, nor asked to pair (#214)
        HubWorkCancelled,    // {}: the hub's background work (#192) stopped before it ended, so nothing of it was kept
        HubWorkChanged,      // {title}: the book's graph changed while the hub worked on it, so it is done again
        HubWorkNoFolder,     // {folder}: where the hub works on a copy of a library can't be made
        HubWorkUnfinished,   // {title}: the graph of the book wasn't built to its end
        HubWorkClaimed,      // {title}: another of the person's hubs claimed the book's graph meanwhile (#196)
        HubStoreRefused,     // {what was asked}: no file of a restic repository the hub keeps for a computer (#196)
        HubStoreUnwritable,  // {file, the system's reason}
        HubDevicesChoice,    // {what was chosen, as what}: no choice for phones and e-readers on the hub (#193)
        HubBadObserverKey,   // {}: not an ed25519 public key's type and Base64 alone (#335)
        HubKeyHasRole,       // {}: the key is a computer's, an observer's or the owner's already
        HubNoSuchObserver,   // {fingerprint}
        HubTooManyObservers, // {the most a hub takes}
        HubObserversUnread,  // {the file}: the list of observers is there and can't be read
        HubWorkNoCopy,       // {library, why}: the copy the hub works on couldn't be made or opened
        HubNoObservers,      // {host}: its Omabook is from before observers
        // What `omabook set` was given, for a computer or a hub (BookSetting, #188).
        DetailsUnreadable,  // {file}
        DetailsNotAnObject, // {file}
        PictureUnreadable,  // {file}
        StatusUnknown,      // {}
        DetailsAtNotATime,  // {}
        IdentifierUnformed, // {what was given}

        // A number that isn't one, or is out of range, changes nothing (#230).
        SeriesIndexNotANumber, // {what was given}
        RatingNotStars,        // {what was given}
        FinishedNotADay,       // {what was given} (#286)
        SectionPastEnd,        // {the last section, what was given}

        // Asking the AI (services); "where" is a server's address, "name" a harness's or program's.
        // Whether another model is tried decides by these (AiProvider::modelToRetry), never by the words.
        AiOff,                   // {}: set to Off in the settings, so nothing is asked of any model or server (#133)
        AiHostedNotAllowed,      // {name}: someone else's computer, and hosted isn't allowed for answers (ADR 0008)
        AiQuickHostedNotAllowed, // {name}: the same for quick work
        HostedNotChosen,         // {where}: someone else's computer, and the plugin asking didn't ask for a hosted one
        AiUnreachable,           // {where, the network's reason}
        AiTimedOut,              // {where}
        AiQuickWaits,            // {where}: quick work waits for its server, away, rather than go to answers' fallback (#174)
        NoFallback,              // {}: no fallback to try, or none that may be used (#174)
        AiWantsKey,              // {where}
        AiRefusedKey,            // {where}
        AnthropicRefusedKey,     // {}
        GeminiNoKey,             // {}: no key for the Gemini API in the keyring (#145)
        GeminiRefusedKey,        // {}
        GeminiNoSound,           // {}: it answered a sentence to read aloud without its sound
        RecordingTooLarge,       // {recording, the most it takes in MB}: too long to be sent at once
        KeyNotKept,              // {the keyring's reason}
        KeyNotForgotten,         // {}
        AiLimited,               // {where, what it said}: busy, or over a rate or a quota
        AiNoModel,               // {where, model}
        AiNoModelSaid,           // {where, model, what it said}
        AiAnswered,              // {where, what it said}
        AiError,                 // {where, HTTP status}
        AiDeclined,              // {}
        AiListsNoModels,         // {where}
        AiModelsElsewhere,       // {where}
        ModelNotPulled,          // {model, where, what it said}: Ollama didn't download it (#172)
        ModelSearchUnanswered,   // {site, the network's reason or its HTTP status}: a search for models (#175)
        ModelHosted,             // {model}: it runs on Ollama's computers, and hosted isn't allowed for the capability
        NoServerToInstallOn,     // {}: no Ollama server for the capability to install a model onto
        ModelNotDownloaded,      // {model, why}: a speech model's file didn't come down
        AiNoCommand,             // {}
        AiPromptUnwritten,       // {}
        AiStopped,               // {name}
        AiProgramSaid,           // {name, what it said}
        AiModelRefused,          // {name, model, what it said}
        AgentReachedForTool,     // {}
        AgentNoAnswer,           // {}
        // Seeing pictures (services; #384, ADR 0008).
        SeeingNoServer,  // {why there is no AI server}: no provider can see pictures
        SeeingHosted,    // {where}: someone else's computer, and hosted isn't allowed for seeing pictures
        SeeingNoVision,  // {model, where}: the model asked can't see pictures
        SeeingNoPicture, // {}: there is no picture to show it
        // Not failures but notes on the way: a refused model, and the one that answered instead.
        AiMainModelReplaced,   // {refused, instead}
        AiMainModelToDefault,  // {refused}
        AiQuickModelReplaced,  // {refused, instead}
        AiQuickModelToDefault, // {refused}
        // The chronology's timelines that branch (library, #171).
        NoThingNumbered,       // {its number}
        NotOfKind,             // {its name, its kind, the kind asked for}
        TimelineNoBranch,      // {name}: a timeline of that name is there, and is no branch
        BranchOffItself,       // {the branch, the timeline it would branch off}
        BranchNotKept,         // {}
        BranchesOffNothing,    // {timeline}
        BranchWordNotKept,     // {branch}
        BranchMadeByBranching, // {}: a branch is not added as a kind of timeline
        AiAnsweredInstead,     // {who answered, the first, away}: the fallback answered (#174)
        // Snapshots of a library, made with restic (services, #181).
        SnapshotsNotSetUp,      // {}
        SnapshotsSetUpAlready,  // {repository}
        SnapshotPasswordUnkept, // {the system's reason}
        SnapshotNotCopied,      // {the database's reason}
        ResticMissing,          // {program}
        ResticFailed,           // {what restic said}
        ResticNoAnswer,         // {repository, seconds}
        ResticNoRepository,     // {repository}
        ResticWrongPassword,    // {repository}
        // Opening snapshots already kept (#292).
        SnapshotRepositoryExists, // {repository}
        SnapshotKeyRefused,       // {repository, why}
        SnapshotPasswordOther,    // {where the password is kept}
        // Going back to a snapshot (#183).
        SnapshotNotFound,      // {id}
        SnapshotIdAmbiguous,   // {id}
        SnapshotNotRestored,   // {why}
        SnapshotBookNotFound,  // {book}
        SnapshotBookAmbiguous, // {book}
        RestoreBookGone,       // {title}
        RestoreFolderTaken,    // {folder}
        RestoreNothingAsked,   // {}
        // Where else the snapshots are kept (services, #182).
        DestinationAbsent,            // {name, folder}: a second disk not plugged in, or not mounted
        DestinationUnknown,           // {name}
        DestinationNameTaken,         // {name}
        DestinationNameInvalid,       // {name}
        DestinationPasswordInPlace,   // {location}: a password in it, which the choices would hold in the clear
        DestinationIsTheRepository,   // {location}
        DestinationCredentialMissing, // {the credential's name}
        DestinationsNotCopied,        // {the destinations' names}
        // Warnings of the snapshots, each saying what to do (services, #184).
        SnapshotPasswordMissing,  // {repository, where its password goes}
        SnapshotDiskAbsent,       // {destination, its folder}
        SnapshotsUnreadable,      // {repository, what restic said}
        SnapshotFailed,           // {repository, what restic said}
        NoSnapshotYet,            // {library, repository}
        SnapshotTooOld,           // {library, repository}, counted: hours
        SnapshotCheckFailed,      // {repository, what restic said}
        SnapshotCheckOverdue,     // {repository}, counted: days
        SnapshotDataCheckFailed,  // {repository, what restic said}
        SnapshotDataCheckOverdue, // {repository}, counted: days
        SnapshotDiskNearlyFull,   // {repository, room left}
        NoSecondDiskCopy,         // {}
        NoCopyAway,               // {}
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
        ExampleNameTwice,   // {the name}
    };
    Q_ENUM(Code)

    // An empty one says nothing; it is only there for Qt's containers and signals.
    Failure() = default;
    Failure(Code code, QStringList arguments, qint64 count = -1) : m_code(code), m_arguments(std::move(arguments)), m_count(count) {}
    explicit Failure(Code code) : m_code(code) {}
    [[nodiscard]] static Failure said(const QString &words) { return {Code::Said, {words}}; }

    [[nodiscard]] Code code() const { return m_code; }
    // The code's own name ("HubWorkUnfinished"): what a report tells it by, with none of its words.
    [[nodiscard]] QString codeName() const;
    [[nodiscard]] const QStringList &arguments() const { return m_arguments; }
    // The sentence, in the language of the translator installed (English without one).
    [[nodiscard]] QString text() const;
    // The sentence in English whatever translator is installed, for the log.
    [[nodiscard]] QString english() const;

    bool operator==(const Failure &) const = default;

private:
    Code m_code = Code::Said;
    QStringList m_arguments;
    qint64 m_count = -1; // the number a counted sentence's %n stands for
};

Q_DECLARE_METATYPE(Failure)
