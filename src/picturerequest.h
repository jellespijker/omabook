#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QString>
#include <QStringView>
#include <chrono>

#include "aiendpoint.h"

// One picture shown to a model on a server of the OpenAI-compatible API, with
// what is asked of it: Chat Completions with an image, as Ollama, llama.cpp,
// LM Studio, vLLM and OpenAI have it. It is the one thing reading handwriting
// (Recognizers::Vision, #84) and seeing pictures (Seeing, #384) share: what is
// sent and how its answer is read. Whether the server may be sent the picture
// is decided before (AiRegistry); this only says how.
namespace PictureRequest {

// POST {server}/chat/completions as JSON, with the server's key where it has one.
[[nodiscard]] QNetworkRequest chat(const AiServer &server, std::chrono::milliseconds timeout);
// What is sent: one message of the person's, the words and then the picture
// as a data URL of its type ("image/png"), answered whole and at temperature 0.
[[nodiscard]] QByteArray body(const QString &model, const QString &prompt, const QByteArray &picture, QStringView mimeType);
// The answer's text, without a thinking model's working inside it or beside it.
[[nodiscard]] QString textOf(const QJsonObject &answer);

} // namespace PictureRequest
