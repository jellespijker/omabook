#include "hubaicommands.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <print>
#include <termios.h>
#include <tuple>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

void printLine(FILE *stream, const QString &text) {
    std::println(stream, "{}", qPrintable(text));
    std::ignore = fflush(stream); // Nothing better to do when the terminal is gone.
}

int failLine(const QString &why) {
    printLine(stderr, why);
    return 1;
}

// A line of standard input, not shown as it is typed at a terminal.
[[nodiscard]] QString secretLine() {
    termios shown{};
    const bool terminal = ::isatty(STDIN_FILENO) != 0 && ::tcgetattr(STDIN_FILENO, &shown) == 0;
    if (terminal) {
        printLine(stderr, u"The key (not shown as you type it):"_s);
        termios hidden = shown;
        hidden.c_lflag &= ~static_cast<tcflag_t>(ECHO);
        std::ignore = ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &hidden); // Shown as typed where it can't be hidden.
    }
    QFile input;
    const QString line = input.open(stdin, QIODevice::ReadOnly) ? QString::fromUtf8(input.readLine(2048)).trimmed() : QString();
    if (terminal)
        std::ignore = ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &shown); // As it was.
    return line;
}

[[nodiscard]] QString word(bool yes) { return yes ? u"yes"_s : u"no"_s; }

// The model that sees a phone's photos (#457), as "ai" says it beside the quick one.
void printSeeing(const QJsonObject &seeing) {
    printLine(stdout, u"\nSeeing pictures (a phone's photos of a shelf, read for spines):"_s);
    const QString provider = seeing["provider"_L1].toString();
    printLine(stdout, u"Provider: %1"_s.arg(provider == "ai-server"_L1 ? u"the hub's AI server"_s : provider));
    if (const QString address = seeing["address"_L1].toString(); !address.isEmpty())
        printLine(stdout,
                  u"Address:  %1%2"_s.arg(address, seeing["in_clear"_L1].toBool() ? u" (unencrypted across a network)"_s : QString()));
    QString model = seeing["model"_L1].toString();
    if (model.isEmpty())
        model = provider == "ai-server"_L1 ? u"the AI server's main model"_s : u"the provider's own"_s;
    printLine(stdout, u"Model:    %1"_s.arg(model));
    printLine(stdout, u"Key set:  %1%2"_s.arg(word(seeing["key"_L1].toBool()),
                                              seeing["key_from_environment"_L1].toBool() ? u" (from the hub's environment)"_s : QString()));
    printLine(stdout, u"Photos may go to someone else's computer: %1"_s.arg(word(seeing["hosted"_L1].toBool())));
    if (const QJsonObject usable = seeing["usable"_L1].toObject(); !usable["available"_L1].toBool())
        printLine(stdout, u"The hub can't read spines with it: %1"_s.arg(usable["message"_L1].toString()));
}

void printAi(const QJsonObject &ai) {
    printLine(stdout, u"Provider: %1"_s.arg(ai["provider"_L1].toString()));
    if (const QString address = ai["address"_L1].toString(); !address.isEmpty())
        printLine(stdout, u"Address:  %1%2"_s.arg(address, ai["in_clear"_L1].toBool() ? u" (unencrypted across a network)"_s : QString()));
    printLine(stdout, u"Model:    %1"_s.arg(ai["model"_L1].toString().isEmpty() ? u"the provider's own"_s : ai["model"_L1].toString()));
    printLine(stdout, u"Key set:  %1%2"_s.arg(word(ai["key"_L1].toBool()),
                                              ai["key_from_environment"_L1].toBool() ? u" (from the hub's environment)"_s : QString()));
    printLine(stdout, u"Work may go to someone else's computer: %1"_s.arg(word(ai["hosted"_L1].toBool())));
    if (const QJsonObject usable = ai["usable"_L1].toObject(); !usable["available"_L1].toBool())
        printLine(stdout, u"The hub can't use it for its work: %1"_s.arg(usable["message"_L1].toString()));
    if (ai.contains("pictures"_L1))
        printSeeing(ai["pictures"_L1].toObject());
    if (const QJsonObject last = ai["changes"_L1].toArray().first().toObject(); !last.isEmpty())
        printLine(stdout, u"\nLast changed by %1 at %2."_s.arg(last["computer"_L1].toString(), last["at"_L1].toString()));
}

void printJson(const QJsonObject &answer) {
    printLine(stdout, QString::fromUtf8(QJsonDocument(answer).toJson(QJsonDocument::Indented)).trimmed());
}

// An option as given; unsaid, what the hub holds where that still says something (`stays`).
[[nodiscard]] QString given(const QCommandLineParser &parser, const QString &option, bool stays, const QJsonValue &held) {
    if (parser.isSet(option))
        return parser.value(option);
    return stays ? held.toString() : QString();
}

// Whether the work may be hosted: as said, else as it was for the same provider.
[[nodiscard]] std::expected<bool, QString> hostedAsked(const QCommandLineParser &parser, bool before) {
    if (!parser.isSet(u"hosted"_s))
        return before;
    const QString said = parser.value(u"hosted"_s);
    if (said != "on"_L1 && said != "off"_L1)
        return std::unexpected(u"--hosted takes on or off."_s);
    return said == "on"_L1;
}

// What `omabook hub ai set` was given over what the hub has now, of its quick model or, with
// --pictures, of the one that sees pictures (`now` that one's): unsaid stays, but the address
// and model of one provider say nothing of another's.
[[nodiscard]] std::expected<QJsonObject, QString> change(const QCommandLineParser &parser, const QJsonObject &now, bool pictures) {
    const QString before = now["provider"_L1].toString();
    const QString provider = parser.isSet(u"provider"_s) ? parser.value(u"provider"_s) : before;
    if (provider == "other"_L1)
        return std::unexpected(u"The hub uses an AI set up on the hub itself; say which to use instead with --provider."_s);
    const bool same = provider == before;
    const auto hosted = hostedAsked(parser, same && now["hosted"_L1].toBool());
    if (!hosted)
        return std::unexpected(hosted.error());
    QJsonObject request{
        {"request", "ai-set"}, {"capability", pictures ? "pictures" : "quick"}, {"provider", provider}, {"hosted", *hosted}};
    const bool addressed = provider == "custom"_L1 || (!pictures && provider == "ollama"_L1);
    if (const QString address = given(parser, u"address"_s, same && addressed, now["address"_L1]); !address.isEmpty())
        request.insert("address"_L1, address);
    if (const QString model = given(parser, u"model"_s, same, now["model"_L1]); !model.isEmpty())
        request.insert("model"_L1, model);
    if (parser.isSet(u"forget-key"_s))
        request.insert("forget_key"_L1, true);
    return request;
}

int set(const QString &host, const QCommandLineParser &parser, const HubClient::Ask &ask) {
    // Asked first: a hub from before is told as such, and is never sent a key.
    const auto now = HubClient::asked(host, ask, {{"request", "ai"}});
    if (!now)
        return failLine(now.error().text());
    const bool pictures = parser.isSet(u"pictures"_s);
    if (pictures && !now->contains("pictures"_L1))
        return failLine(Failure(Failure::Code::HubTooOld, {host}).text());
    auto request = change(parser, pictures ? now->value("pictures"_L1).toObject() : *now, pictures);
    if (!request)
        return failLine(request.error());
    if (parser.isSet(u"read-key"_s)) {
        const QString key = secretLine();
        if (key.isEmpty())
            return failLine(u"Give the key on standard input, such as: omabook hub ai set <host> --read-key < file"_s);
        request->insert("key"_L1, key);
    }
    auto answer = HubClient::asked(host, ask, *request);
    if (answer && !answer->value("applied"_L1).toBool()) {
        const QJsonObject confirm = answer->value("confirm"_L1).toObject();
        printLine(stdout, u"Books waiting: %1. The hub would send up to about %2 characters of them, in %3 requests, to %4, "
                          "and every book synced to it later."_s.arg(
                              QString::number(confirm["books"_L1].toInteger()), QString::number(confirm["characters"_L1].toInteger()),
                              QString::number(confirm["requests"_L1].toInteger()), confirm["to"_L1].toString()));
        if (!parser.isSet(u"yes"_s))
            return failLine(u"Nothing was changed. To allow this, run the same command with --yes."_s);
        request->insert("confirm"_L1, QJsonObject{{"books", confirm["books"_L1]}});
        answer = HubClient::asked(host, ask, *request);
    }
    if (!answer)
        return failLine(answer.error().text());
    if (!answer->value("applied"_L1).toBool())
        return failLine(u"More books came to wait meanwhile, so nothing was changed. Run the command again."_s);
    if (parser.isSet(u"json"_s))
        printJson(*answer);
    else
        printAi(*answer);
    return 0;
}

int test(const QString &host, const QCommandLineParser &parser, const HubClient::Ask &ask) {
    const auto tested = HubClient::testAi(host, ask, {.hostedOnce = parser.isSet(u"send-once"_s), .pictures = parser.isSet(u"pictures"_s)});
    if (!tested)
        return failLine(tested.error().text());
    const bool passed = tested->value("state"_L1).toString() == "passed"_L1;
    if (parser.isSet(u"json"_s))
        printJson(*tested);
    else if (passed)
        printLine(stdout, u"The hub got an answer in %1 ms: %2"_s.arg(QString::number(tested->value("ms"_L1).toInteger()),
                                                                      tested->value("said"_L1).toString()));
    else
        printLine(stderr,
                  u"The test failed on the hub (%1): %2%3"_s.arg(tested->value("why"_L1).toString(), tested->value("message"_L1).toString(),
                                                                 tested->value("why"_L1).toString() == "hosted-not-allowed"_L1
                                                                     ? u" To send this one test there all the same: --send-once"_s
                                                                     : QString()));
    return passed ? 0 : 1;
}

} // namespace

void addHubAiOptions(QCommandLineParser &parser) {
    parser.addOption({u"provider"_s,
                      u"With ai set: off, ollama, openai, custom or gemini; with --pictures, ai-server (the hub's AI server), custom or "
                      "gemini."_s,
                      u"provider"_s});
    parser.addOption({u"address"_s, u"With ai set: the AI server's address as the hub reaches it (ollama, custom)."_s, u"url"_s});
    parser.addOption({u"pictures"_s, u"With ai set and ai test: the model the hub sees pictures with, which reads the spines in a phone's "
                                     "photos of a shelf, rather than the one its work on the books uses."_s});
    parser.addOption({u"model"_s, u"With ai set: the model's name."_s, u"model"_s});
    parser.addOption({u"hosted"_s, u"With ai set: whether the work may go to someone else's computer."_s, u"on|off"_s});
    parser.addOption({u"read-key"_s, u"With ai set: keep the provider's key, read from standard input."_s});
    parser.addOption({u"forget-key"_s, u"With ai set: forget the provider's key."_s});
    parser.addOption(
        {u"yes"_s,
         u"With ai set or work: allow hosted work on the books waiting, as told; with backups restore: put the book back without asking."_s});
    parser.addOption({u"send-once"_s, u"With ai test: send this one test to someone else's computer."_s});
}

int runHubAiCommand(QStringList words, const QCommandLineParser &parser, const std::function<HubClient::Ask(const QString &host)> &ask) {
    const QString what = words.value(0) == "set"_L1 || words.value(0) == "test"_L1 ? words.takeFirst() : QString();
    if (words.size() > 1)
        return failLine(u"Usage: omabook hub ai [set|test] [<host>]"_s);
    const QString host = words.value(0);
    const HubClient::Ask asking = ask(host);
    if (what == "set"_L1)
        return set(host, parser, asking);
    if (what == "test"_L1)
        return test(host, parser, asking);
    const auto answer = HubClient::asked(host, asking, {{"request", "ai"}});
    if (!answer)
        return failLine(answer.error().text());
    if (parser.isSet(u"json"_s))
        printJson(*answer);
    else
        printAi(*answer);
    return 0;
}
