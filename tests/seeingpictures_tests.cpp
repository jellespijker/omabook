// Seeing pictures, the seventh AI capability (#384, ADR 0008): a picture and
// what is asked of it go to the provider chosen for it, on the person's own
// server unless they allowed a hosted one for seeing pictures, and never with
// the AI Off; where none can see pictures it is refused with why, as a code.

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "aiendpoint.h"
#include "aiprivacy.h"
#include "airegistry.h"
#include "fakeaiserver.h"
#include "fixtures.h"
#include "gemini.h"
#include "secretstore.h"
#include "seeing.h"
#include "serverreach.h"
#include "settings.h"

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

// Omabook's first start: a config.json written new, with an AI server chosen.
struct Bench {
    QTemporaryDir dir;
    Settings settings{dir.filePath("config.json")};

    Bench() {
        AiPrivacy::carryOver(settings);
        settings.setAiProvider("openai");
    }
    // The AI server answers come from, with its main model.
    void serve(const QString &url, const QString &model = u"llava"_s) {
        settings.setAiEndpoint({{"preset", "custom"}, {"base_url", url}});
        settings.setAiModelFor(AiEndpoints::modelsKey(settings), u"main"_s, model);
    }
    // What is chosen for seeing pictures alone, under `capabilities`.
    void choose(const QJsonObject &fields) {
        QJsonObject all = settings.capabilities();
        QJsonObject one = all.value("pictures").toObject();
        for (auto field = fields.begin(); field != fields.end(); ++field)
            one.insert(field.key(), field.value());
        all.insert("pictures", one);
        settings.setCapabilities(all);
    }
};

[[nodiscard]] Seeing::Picture shelf() { return {.bytes = Fixtures::picture(8, 6, Qt::darkGreen, "JPG"), .mimeType = u"image/jpeg"_s}; }

// The parts of the one message a server of the OpenAI-compatible API was sent.
[[nodiscard]] QJsonArray partsOf(const FakeServer::Request &request) {
    return request.json().value("messages").toArray().at(0).toObject().value("content").toArray();
}

} // namespace

class SeeingPicturesTests : public QObject {
    Q_OBJECT

    SessionSecrets m_secrets;

private slots:
    // Keys in a keyring of the test's own, Gemini's among them; each server asked anew whether it is there.
    void initTestCase() { Secrets::useInstead(&m_secrets); }
    void cleanupTestCase() { Secrets::useInstead(nullptr); }
    void init() {
        QVERIFY(Gemini::keepKey(u"gemini-test-key"_s, m_secrets));
        ServerReach::forget();
    }

    // The picture and what is asked of it reach the person's own server, and
    // what its model answers comes back.
    void aPictureAndItsPromptGoToTheOwnServerByDefault() {
        FakeServer server;
        server.read(u"Moby-Dick, Herman Melville"_s);
        Bench bench;
        bench.serve(server.url());
        const Seeing::Picture picture = shelf();

        const auto answer = AiRegistry::see(bench.settings, picture, u"Which books stand here?"_s);

        QVERIFY2(answer, qPrintable(Fixtures::whyNot(answer)));
        QCOMPARE(*answer, u"Moby-Dick, Herman Melville"_s);
        QCOMPARE(server.received.size(), 1);
        QCOMPARE(server.received.first().line, QByteArray("POST /v1/chat/completions HTTP/1.1"));
        QCOMPARE(server.received.first().json().value("model").toString(), u"llava"_s);
        const QJsonArray parts = partsOf(server.received.first());
        QCOMPARE(parts.at(0).toObject().value("text").toString(), u"Which books stand here?"_s);
        QCOMPARE(parts.at(1).toObject().value("image_url").toObject().value("url").toString(),
                 u"data:image/jpeg;base64,"_s + QString::fromLatin1(picture.bytes.toBase64()));
        const CapabilityStatus status = AiRegistry::status(bench.settings, Capability::Pictures);
        QVERIFY(status.available);
        QVERIFY(!status.hosted);
        QCOMPARE(status.model, u"llava"_s);
    }

    // Someone else's computer is shown nothing until hosted is allowed for
    // seeing pictures itself: allowing it for answers or handwriting allows
    // nothing here, and one asking who kept to the person's own is still refused.
    void aHostedProviderIsRefusedUnlessAllowedForSeeingPictures() {
        FakeServer server;
        server.read(u"A shelf of novels"_s);
        Bench bench;
        // A model that runs elsewhere is someone else's computer, however near its server.
        bench.serve(server.url(), u"llava:cloud"_s);
        QJsonObject all = bench.settings.capabilities();
        for (const char *other : {"answers", "quick", "handwriting", "embeddings"})
            all.insert(other, QJsonObject{{"hosted", true}});
        bench.settings.setCapabilities(all);

        const auto refused = AiRegistry::see(bench.settings, shelf(), u"Which books stand here?"_s);

        QVERIFY(!refused);
        QCOMPARE(refused.error().code(), Failure::Code::SeeingHosted);
        QVERIFY2(Fixtures::whyNot(refused).contains("llava:cloud"), qPrintable(Fixtures::whyNot(refused)));
        const CapabilityStatus status = AiRegistry::status(bench.settings, Capability::Pictures);
        QVERIFY(!status.available);
        QCOMPARE(Capabilities::lackName(status.why), u"hosted-not-allowed"_s);
        QTest::qWait(100);
        QVERIFY(server.received.isEmpty());

        bench.choose({{"hosted", true}});
        // One asking who kept to the person's own computers is not sent there either.
        const auto kept = AiRegistry::see(bench.settings, shelf(), u"Which books stand here?"_s, false);
        QVERIFY(!kept);
        QCOMPARE(kept.error().code(), Failure::Code::HostedNotChosen);
        QVERIFY(server.received.isEmpty());

        const auto answer = AiRegistry::see(bench.settings, shelf(), u"Which books stand here?"_s);
        QVERIFY2(answer, qPrintable(Fixtures::whyNot(answer)));
        QCOMPARE(*answer, u"A shelf of novels"_s);
        QCOMPARE(server.received.size(), 1);
        QVERIFY(AiRegistry::status(bench.settings, Capability::Pictures).hosted);
    }

    // AI Off is off for pictures too: nothing is shown to any server, the
    // person's own included, whatever is allowed.
    void nothingIsSentWithTheAiOff() {
        FakeServer server;
        server.read(u"A shelf of novels"_s);
        Bench bench;
        bench.serve(server.url());
        bench.choose({{"hosted", true}});
        bench.settings.setAiProvider("off");

        const auto refused = AiRegistry::see(bench.settings, shelf(), u"Which books stand here?"_s, true);

        QVERIFY(!refused);
        QCOMPARE(refused.error().code(), Failure::Code::AiOff);
        QCOMPARE(Capabilities::lackName(AiRegistry::status(bench.settings, Capability::Pictures).why), u"ai-off"_s);
        QTest::qWait(100);
        QVERIFY(server.received.isEmpty());
    }

    // With no provider that can see pictures it is refused with its own code,
    // which the status and `omabook info --json` say as `no-server`.
    void withNoProviderItSaysWhy() {
        Bench bench;
        bench.settings.setAiEndpoint({{"preset", "custom"}, {"base_url", ""}});

        const auto refused = AiRegistry::see(bench.settings, shelf(), u"Which books stand here?"_s);

        QVERIFY(!refused);
        QCOMPARE(refused.error().code(), Failure::Code::SeeingNoServer);
        QVERIFY2(Fixtures::whyNot(refused).startsWith("Nothing here can see pictures"), qPrintable(Fixtures::whyNot(refused)));
        const QJsonObject described = AiRegistry::describe(bench.settings).value("pictures").toObject();
        QCOMPARE(described.value("available").toBool(), false);
        QCOMPARE(described.value("why").toString(), u"no-server"_s);
        QCOMPARE(described.value("message").toString(), refused.error().text());
    }

    // A server and a model for pictures alone, in `capabilities.pictures`: the
    // AI server is then shown nothing. With no model named, the first the
    // server lists sees.
    void aServerOfItsOwnSeesInPlaceOfTheAiServer() {
        FakeServer aiServer;
        FakeServer own;
        own.answering = [](const FakeServer::Request &request) {
            if (request.line.startsWith("GET"))
                return FakeServer::Reply{.status = "200 OK", .body = R"({"data": [{"id": "qwen2.5vl:3b"}, {"id": "llama3.2"}]})"};
            return FakeServer::Reply{
                .status = "200 OK", .body = R"({"choices": [{"message": {"role": "assistant", "content": "<think>spines</think>Dune"}}]})"};
        };
        Bench bench;
        bench.serve(aiServer.url());
        bench.choose({{"url", own.url()}, {"model", "minicpm-v"}});

        const auto answer = AiRegistry::see(bench.settings, shelf(), u"Which books stand here?"_s);

        QVERIFY2(answer, qPrintable(Fixtures::whyNot(answer)));
        // A thinking model's working is not its answer.
        QCOMPARE(*answer, u"Dune"_s);
        QCOMPARE(own.received.size(), 1);
        QCOMPARE(own.received.first().json().value("model").toString(), u"minicpm-v"_s);
        QVERIFY(aiServer.received.isEmpty());

        bench.choose({{"model", ""}});
        QVERIFY(AiRegistry::see(bench.settings, shelf(), u"Which books stand here?"_s));
        QCOMPARE(own.received.last().json().value("model").toString(), u"qwen2.5vl:3b"_s);
        QVERIFY(aiServer.received.isEmpty());
    }

    // Why a server didn't answer is a code: a model that can't see pictures,
    // one the server hasn't, a server away; and no picture is never sent.
    void whyItFailedIsACode() {
        FakeServer server;
        Bench bench;
        bench.serve(server.url(), u"llama3.2"_s);
        server.answer({{"error", QJsonObject{{"message", "this model does not support image input"}}}}, "400 Bad Request");
        const auto blind = AiRegistry::see(bench.settings, shelf(), u"Which books stand here?"_s);
        QVERIFY(!blind);
        QCOMPARE(blind.error().code(), Failure::Code::SeeingNoVision);
        QVERIFY2(Fixtures::whyNot(blind).contains("llama3.2"), qPrintable(Fixtures::whyNot(blind)));

        server.answer({{"error", QJsonObject{{"message", "model 'llama3.2' not found"}}}}, "404 Not Found");
        const auto missing = AiRegistry::see(bench.settings, shelf(), u"Which books stand here?"_s);
        QVERIFY(!missing);
        QCOMPARE(missing.error().code(), Failure::Code::AiNoModelSaid);

        const qsizetype sent = server.received.size();
        const auto none = AiRegistry::see(bench.settings, {}, u"Which books stand here?"_s);
        QVERIFY(!none);
        QCOMPARE(none.error().code(), Failure::Code::SeeingNoPicture);
        QCOMPARE(server.received.size(), sent);

        bench.serve(u"http://127.0.0.1:1/v1"_s);
        const auto away = AiRegistry::see(bench.settings, shelf(), u"Which books stand here?"_s);
        QVERIFY(!away);
        QCOMPARE(away.error().code(), Failure::Code::AiUnreachable);
    }

    // Gemini, chosen for seeing pictures: someone else's computer, so only
    // where hosted is allowed for it; the picture goes inline with its type.
    void geminiSeesOnlyWhereHostedIsAllowed() {
        FakeServer server;
        server.answer(
            {{"candidates", QJsonArray{QJsonObject{{"content", QJsonObject{{"parts", QJsonArray{QJsonObject{{"text", " Emma "}}}}}}}}}});
        Bench bench;
        bench.settings.setGemini({{"url", server.url()}});
        bench.choose({{"provider", "gemini"}});

        const auto refused = AiRegistry::see(bench.settings, shelf(), u"Which books stand here?"_s);
        QVERIFY(!refused);
        QCOMPARE(refused.error().code(), Failure::Code::SeeingHosted);
        QVERIFY(server.received.isEmpty());

        bench.choose({{"hosted", true}});
        const Seeing::Picture picture = shelf();
        const auto answer = AiRegistry::see(bench.settings, picture, u"Which books stand here?"_s);
        QVERIFY2(answer, qPrintable(Fixtures::whyNot(answer)));
        QCOMPARE(*answer, u"Emma"_s);
        QCOMPARE(server.received.size(), 1);
        QVERIFY2(server.received.first().line.contains("/models/gemini-3.8-flash:generateContent"), server.received.first().line);
        const QJsonArray parts = server.received.first().json().value("contents").toArray().at(0).toObject().value("parts").toArray();
        QCOMPARE(parts.at(0).toObject().value("text").toString(), u"Which books stand here?"_s);
        const QJsonObject inlined = parts.at(1).toObject().value("inlineData").toObject();
        QCOMPARE(inlined.value("mimeType").toString(), u"image/jpeg"_s);
        QCOMPARE(inlined.value("data").toString(), QString::fromLatin1(picture.bytes.toBase64()));
    }

    // A config.json from before seeing pictures allows no hosted provider for
    // it, whatever it allowed for the others.
    void anOlderConfigAllowsNoHostedProviderForPictures() {
        QTemporaryDir dir;
        const QString path = dir.filePath("config.json");
        Fixtures::write(path, QJsonDocument(QJsonObject{{"ai_provider", "claude"},
                                                        {"recognition", QJsonObject{{"hosted", true}}},
                                                        {"meaning", QJsonObject{{"hosted", true}}},
                                                        {"read_aloud", QJsonObject{{"hosted", true}}}})
                                  .toJson());
        Settings settings(path);
        // Before it is carried over, and after.
        QVERIFY(!AiPrivacy::hostedAllowed(settings, Capability::Pictures));
        AiPrivacy::carryOver(settings);
        QVERIFY(AiPrivacy::hostedAllowed(settings, Capability::Handwriting));
        QVERIFY(!AiPrivacy::hostedAllowed(settings, Capability::Pictures));
        // One carried over by an Omabook from before it has no `pictures` at all.
        QJsonObject all = settings.capabilities();
        all.remove("pictures");
        settings.setCapabilities(all);
        QVERIFY(!AiPrivacy::hostedAllowed(settings, Capability::Pictures));
    }

    // A fallback chosen for seeing pictures stands in while the first can't be
    // reached (#174); none is taken by itself.
    void aFallbackSeesOnlyWhereOneIsChosen() {
        FakeServer second;
        second.read(u"Persuasion"_s);
        Bench bench;
        bench.serve(u"http://127.0.0.1:1/v1"_s);
        ServerReach::forget();
        QVERIFY(AiRegistry::status(bench.settings, Capability::Pictures).insteadOf.isEmpty());

        bench.choose({{"fallback", QJsonObject{{"to", "server"}, {"url", second.url()}, {"model", "qwen2.5vl:3b"}}}});
        ServerReach::forget();
        const auto answer = AiRegistry::see(bench.settings, shelf(), u"Which books stand here?"_s);
        QVERIFY2(answer, qPrintable(Fixtures::whyNot(answer)));
        QCOMPARE(*answer, u"Persuasion"_s);
        QCOMPARE(second.received.first().json().value("model").toString(), u"qwen2.5vl:3b"_s);
        QCOMPARE(AiRegistry::status(bench.settings, Capability::Pictures).insteadOf, u"127.0.0.1"_s);
    }
};

QTEST_GUILESS_MAIN(SeeingPicturesTests)
#include "seeingpictures_tests.moc"
