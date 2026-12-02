#pragma once

#include <QByteArray>
#include <QString>
#include <chrono>
#include <expected>

#include "aiendpoint.h"
#include "aiprivacy.h"
#include "failure.h"

class Settings;

// Seeing pictures (#384, ADR 0008): a picture is shown to a model that sees,
// with what is asked of it in words, and the model's answer comes back as
// text. A capability of its own, beside handwriting: recognition answers with
// the words written and their moments (Recognition), this with whatever was
// asked for, which the one asking reads (a shelf's spines, #385). The two share
// only how a picture is sent to a server (PictureRequest).
//
// A picture may be of the person's home, so it goes by the privacy rule
// (AiPrivacy) for this capability alone: to their own servers (this computer,
// the tailnet, an address they marked as theirs), and to someone else's only
// where they allowed hosted for seeing pictures; never with the AI Off.
//
// config.json's `capabilities.pictures` holds what is chosen:
//   "hosted"    whether a hosted provider may be shown a picture
//   "provider"  "gemini" for the Gemini API (#145); else a server
//   "url"       a server of the OpenAI-compatible API pictures alone are sent
//               to (its key in the keyring by its address); else the AI server
//   "model"     the vision model that sees them; else, on the AI server, its
//               main model; else the first the server lists
namespace Seeing {

// A picture as it is sent: its bytes as they are in a file, and their type.
struct Picture {
    QByteArray bytes;
    QString mimeType = QStringLiteral("image/jpeg");
};

// Where pictures are seen, and whether that is someone else's computer.
struct Route {
    AiServer server;
    QString model; // empty where none is named or known: the first the server lists, found by asking
    bool hosted = false;
    // Gemini's own API rather than the OpenAI-compatible one; `server` then
    // has its address and key.
    bool gemini = false;
    // Where the first server can't be reached and `server` is the fallback
    // chosen for seeing pictures (#174), what the first is called.
    QString insteadOf;
};
// The route the settings choose. Fails with AiOff when the AI is off, with
// SeeingNoServer when no provider can see pictures, with SeeingHosted (or
// HostedNotChosen, for one asking who kept to the person's own) when the one
// there is may not be shown one, and with GeminiNoKey. No server is asked
// anything; only whether the first can be reached at all, where a fallback is
// chosen for when it can't (AiFallback). Asked through AiRegistry::seeing, as every use of a model is.
[[nodiscard]] std::expected<Route, Failure> route(const Settings &settings, AiPrivacy::HostedAsked asked = std::nullopt);

// Shows the picture to the route's model with the prompt and waits for its
// answer, at most `timeout`: for a thread of its own or the command line. The
// answer is the model's text as it wrote it, trimmed, its thinking left out;
// it may be empty. Fails with SeeingNoPicture for no picture, SeeingNoVision
// where the model says it can't see, AiDeclined, and else as every request to
// a server fails (AiFailures::ofServer: AiUnreachable, AiTimedOut, AiWantsKey,
// AiRefusedKey, AiNoModel, AiNoModelSaid, AiLimited, AiAnswered, AiError;
// GeminiRefusedKey; AiListsNoModels and AiModelsElsewhere where no model was named).
[[nodiscard]] std::expected<QString, Failure> ask(const Route &route, const Picture &picture, const QString &prompt,
                                                  std::chrono::milliseconds timeout = std::chrono::minutes(5));

} // namespace Seeing
