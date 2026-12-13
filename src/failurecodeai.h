// The codes of Failure for asking the AI, seeing pictures, the models that answered instead, and
// the chronology's timelines: the part of FailureCodes::Code (failurecode.h) that they are,
// included inside it and nowhere else, as their words are kept apart in failureai.cpp.

#pragma once

// Enumerators read inside FailureCodes::Code, which clang-format can't see from here.
// The last has no comma: failurecode.h puts it after the include, for moc.
// clang-format off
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
    AiAnsweredInstead      // {who answered, the first, away}: the fallback answered (#174)
    // clang-format on
