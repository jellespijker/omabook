// The sentences of Failure's codes for asking the AI, seeing pictures, the models that answered
// instead, and the chronology's timelines (failurecodeai.h). %1, %2... are a failure's arguments,
// in order.

#include <array>

#include "failurewords.h"

namespace {

using FailureWords::tr;

constexpr auto wordings = std::to_array<FailureWords::Wording>({
    {Failure::Code::AiOff, tr("AI is turned off in the settings.")},
    {Failure::Code::AiHostedNotAllowed,
     tr("%1 is someone else's computer, and answers come only from your own unless you allow a hosted one for them in the settings.")},
    {Failure::Code::AiQuickHostedNotAllowed,
     tr("%1 is someone else's computer, and quick work is done only by your own unless you allow a hosted one for it in the settings.")},
    {Failure::Code::HostedNotChosen, tr("%1 is someone else's computer, and the plugin asked for your own computers only.")},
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
});

} // namespace

std::span<const FailureWords::Wording> FailureWords::ai() { return wordings; }
