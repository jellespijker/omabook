#include "hubobservercommands.h"

#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <expected>
#include <print>
#include <tuple>
#include <unistd.h>

#include "hubcomputers.h"
#include "hublinks.h"
#include "hubobserve.h"
#include "hubobservers.h"
#include "hubplace.h"
#include "hubsession.h"
#include "log.h"
#include "sshkey.h"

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

void printJson(const QJsonValue &value) {
    const QJsonDocument document = value.isArray() ? QJsonDocument(value.toArray()) : QJsonDocument(value.toObject());
    printLine(stdout, QString::fromUtf8(document.toJson(QJsonDocument::Indented)).trimmed());
}

// The hub meant: the one named, or the one this computer is linked to.
[[nodiscard]] std::expected<QString, QString> hubMeant(const QString &named) {
    if (!named.isEmpty())
        return named;
    const QList<HubLinks::Hub> linked = HubLinks().hubs();
    if (linked.size() == 1)
        return linked.first().host;
    return std::unexpected(linked.isEmpty() ? u"This computer is linked to no hub. Link it: omabook hub add <host>"_s
                                            : u"This computer is linked to more than one hub: name one."_s);
}

[[nodiscard]] QString described(const QJsonObject &observer) {
    return u"%1  reads %2, %3, added %4"_s.arg(observer["fingerprint"_L1].toString(), observer["library"_L1].toString(),
                                               observer["titles"_L1].toBool() ? u"with titles"_s : u"without titles"_s,
                                               observer["added"_L1].toString());
}

// `add [<host>] <key>`: the key as one argument, its public line as its file
// has it. A comment on it stays here: the hub gets its type and its Base64.
int add(const QStringList &words, const QCommandLineParser &parser) {
    const auto key = SshKey::parse(words.last());
    if (!key)
        return failLine(Failure(Failure::Code::HubBadObserverKey).text());
    const auto host = hubMeant(words.size() == 2 ? words.first() : QString());
    if (!host)
        return failLine(host.error());
    QJsonObject request{{"request", "observer-add"}, {"key", SshKey::line(*key)}, {"titles", parser.isSet(u"titles"_s)}};
    if (parser.isSet(u"library"_s))
        request.insert("library"_L1, parser.value(u"library"_s));
    const auto answer = HubLinks().observers(*host, request);
    if (!answer)
        return failLine(answer.error().text());
    if (parser.isSet(u"json"_s)) {
        printJson(*answer);
        return 0;
    }
    const QJsonObject observer = answer->value("observer"_L1).toObject();
    printLine(stdout, u"The observer is added to the hub at %1. It may read the hub's report and nothing else, with the reading "
                      "of %2, %3."_s.arg(*host, observer["library"_L1].toString(),
                                         observer["titles"_L1].toBool() ? u"titles and the current book's cover included"_s
                                                                        : u"without titles or covers"_s));
    printLine(stdout, u"Its key: %1"_s.arg(observer["fingerprint"_L1].toString()));
    const QJsonArray hostKeys = answer->value("host_keys"_L1).toArray();
    printLine(stdout, hostKeys.isEmpty()
                          ? u"The hub couldn't read its ssh host key. On the hub, ssh-keygen -lf on its sshd's public host key "
                            "shows the fingerprint for the observer to pin."_s
                          : u"Give the observer the hub's address as ssh reaches it, and have it pin the hub's host key:"_s);
    for (const auto &hostKey : hostKeys)
        printLine(stdout, u"  %1 %2"_s.arg(hostKey["type"_L1].toString(), hostKey["fingerprint"_L1].toString()));
    return 0;
}

int list(const QStringList &words, const QCommandLineParser &parser) {
    const auto host = hubMeant(words.value(0));
    if (!host)
        return failLine(host.error());
    const auto answer = HubLinks().observers(*host, {{"request", "observers"}});
    if (!answer)
        return failLine(answer.error().text());
    const QJsonArray observers = answer->value("observers"_L1).toArray();
    if (parser.isSet(u"json"_s)) {
        printJson(observers);
        return 0;
    }
    if (observers.isEmpty())
        printLine(stdout, u"The hub at %1 has no observers."_s.arg(*host));
    for (const auto &observer : observers)
        printLine(stdout, u"  "_s + described(observer.toObject()));
    return 0;
}

// `remove [<host>] <fingerprint>`.
int remove(const QStringList &words) {
    const auto host = hubMeant(words.size() == 2 ? words.first() : QString());
    if (!host)
        return failLine(host.error());
    const auto answer = HubLinks().observers(*host, {{"request", "observer-remove"}, {"fingerprint", words.last()}});
    if (!answer)
        return failLine(answer.error().text());
    printLine(stdout, u"The observer %1 is removed from the hub at %2: it is refused from now on. A report being sent to it "
                      "already is sent to its end."_s.arg(words.last(), *host));
    return 0;
}

// An observer's key's forced command (HubObserve), as the observer whose key
// has `fingerprint`.
int observe(const QString &fingerprint) {
    // However slowly it is read from or written to, it ends: the kernel stops it.
    std::ignore = ::alarm(static_cast<unsigned>(HubObserve::longest.count())); // none was set before
    const HubPlace place = HubPlace::usual();
    // What it refuses is in the hub's log and only there: its standard error goes back to the client.
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &) {});
    Log::install(u"hub"_s, place.state());
    const auto answered = [](const HubObserve::Answer &answer) {
        printLine(stdout, QString::fromUtf8(QJsonDocument(answer.line).toJson(QJsonDocument::Compact)));
        return answer.code;
    };
    const auto refuse = [&](const QString &code, const QString &logged) {
        qCWarning(lcHub).noquote() << "The observer's key" << HubSession::shown(fingerprint) << logged + u": refused."_s;
        return answered({.line = HubObserve::refusal(code), .code = 1});
    };
    // Read only to be refused: nothing of it is ever taken as what the observer says.
    if (const QString asked = qEnvironmentVariable("SSH_ORIGINAL_COMMAND"); !HubObserve::asksForReport(asked))
        return refuse(u"only-report"_s, u"asked to run "_s + HubSession::shown(asked));
    // The key's line forbids both (restrict); should either come along all the same, nothing is answered.
    if (qEnvironmentVariableIsSet("SSH_TTY") || ::isatty(STDIN_FILENO) != 0)
        return refuse(u"only-report"_s, u"came with a terminal"_s);
    if (qEnvironmentVariableIsSet("SSH_AUTH_SOCK"))
        return refuse(u"only-report"_s, u"came with a forwarded agent"_s);
    // Removed, it is refused at once, even over a connection that was open before.
    if (!HubComputers::usual(place).observers().byFingerprint(fingerprint))
        return refuse(u"not-an-observer"_s, u"is no observer's"_s);
    const auto taken = HubObserve::Place::take(place.state(), fingerprint);
    if (!taken)
        return refuse(u"busy"_s, u"asked while as many of its asks as may be were being answered"_s);
    const auto said = HubObserve::readInput(STDIN_FILENO);
    const auto cover = said ? HubObserve::coverIn(*said) : std::nullopt;
    if (!cover)
        return refuse(u"bad-input"_s, u"sent something other than a cover's id"_s);
    return answered(HubObserve::ask(place.socket(), fingerprint, *cover));
}

} // namespace

bool isHubObserverCommand(const QString &what) { return what == u"observer"_s || what == u"observe"_s; }

int runHubObserverCommand(const QString &what, const QStringList &words, const QCommandLineParser &parser) {
    if (what == u"observe"_s)
        return words.isEmpty() && parser.isSet(u"key"_s) ? observe(parser.value(u"key"_s)) : failLine(parser.helpText().trimmed());
    const QString verb = words.value(0);
    const QStringList rest = words.mid(1);
    if (verb == u"add"_s && (rest.size() == 1 || rest.size() == 2))
        return add(rest, parser);
    if (verb == u"list"_s && rest.size() <= 1)
        return list(rest, parser);
    if (verb == u"remove"_s && (rest.size() == 1 || rest.size() == 2))
        return remove(rest);
    return failLine(parser.helpText().trimmed());
}
