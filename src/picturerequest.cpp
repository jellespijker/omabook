#include "picturerequest.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QUrl>

#include "thinkingfilter.h"

using namespace Qt::StringLiterals;

QNetworkRequest PictureRequest::chat(const AiServer &server, std::chrono::milliseconds timeout) {
    QNetworkRequest http(QUrl(server.baseUrl + u"/chat/completions"_s));
    if (const QString key = server.currentKey(); !key.isEmpty())
        http.setRawHeader("Authorization", "Bearer " + key.toUtf8());
    http.setTransferTimeout(timeout);
    http.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
    return http;
}

QByteArray PictureRequest::body(const QString &model, const QString &prompt, const QByteArray &picture, QStringView mimeType) {
    const QJsonArray content{
        QJsonObject{{"type", "text"}, {"text", prompt}},
        QJsonObject{{"type", "image_url"},
                    {"image_url", QJsonObject{{"url", u"data:%1;base64,"_s.arg(mimeType) + QString::fromLatin1(picture.toBase64())}}}},
    };
    const QJsonObject body{{"model", model},
                           {"stream", false},
                           {"temperature", 0},
                           {"messages", QJsonArray{QJsonObject{{"role", "user"}, {"content", content}}}}};
    return QJsonDocument(body).toJson(QJsonDocument::Compact);
}

QString PictureRequest::textOf(const QJsonObject &answer) {
    const QJsonObject message = answer.value("choices"_L1).toArray().at(0).toObject().value("message"_L1).toObject();
    // A thinking model's working is never the text, inside the answer or beside it.
    ThinkingFilter thinking;
    const QString text = thinking.take(message.value("content"_L1).toString());
    return (text + thinking.finish()).trimmed();
}
