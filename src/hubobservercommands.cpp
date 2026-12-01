#include "hubobservercommands.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <expected>
#include <tuple>
#include <unistd.h>

#include "clioutput.h"
#include "helprequest.h"
#include "hubcomputers.h"
#include "hublinks.h"
#include "hubobserve.h"
#include "hubobserverrequests.h"
#include "hubobservers.h"
#include "hubplace.h"
#include "hubsession.h"
#include "log.h"
#include "sshkey.h"

using namespace Qt::StringLiterals;

namespace {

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
    const QString by = observer["added_by"_L1].toString();
    return u"%1  reads %2, %3, added %4%5"_s.arg(observer["fingerprint"_L1].toString(), observer["library"_L1].toString(),
                                                 observer["titles"_L1].toBool() ? u"with titles"_s : u"without titles"_s,
                                                 observer["added"_L1].toString(), by.isEmpty() ? QString() : u" by "_s + by);
}

// Whether `list` or `remove` with no hub named means this one: the computer run
// on is a hub, which is linked to none of its own.
[[nodiscard]] bool meantHere(const QString &named) {
    if (!named.isEmpty())
        return false;
    const HubPlace place = HubPlace::usual();
    // A list that can't be read is this hub's too: the command says so.
    const auto kept = HubComputers::usual(place).observers().kept();
    return !place.libraries().isEmpty() || !kept || !kept->isEmpty();
}

// What `list` and `remove` ask: of this hub's own observers, by its own user
// (its host then empty), or of the hub the words mean, over this computer's
// session with it.
struct Asked {
    QString host;
    QJsonObject answer;

    [[nodiscard]] QString hub() const { return host.isEmpty() ? u"this hub"_s : u"the hub at "_s + host; }
};

[[nodiscard]] std::expected<Asked, QString> askHub(const QString &named, const QJsonObject &request) {
    if (!meantHere(named)) {
        const auto host = hubMeant(named);
        if (!host)
            return std::unexpected(host.error());
        const auto answer = HubLinks().observers(*host, request);
        if (!answer)
            return std::unexpected(answer.error().text());
        return Asked{.host = *host, .answer = *answer};
    }
    // What is removed here is in the hub's log, as what a computer removes, and said by the command alone.
    const HubPlace place = HubPlace::usual();
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &) {});
    Log::install(u"hub"_s, place.state());
    const QJsonObject answer = HubObserverRequests::answer(request, HubComputers::usual(place).observers(), {}, {});
    if (!answer.value("ok"_L1).toBool())
        return std::unexpected(answer.value("error"_L1).toString());
    return Asked{.host = {}, .answer = answer};
}

// `add [<host>] <key>`: the key as one argument, its public line as its file
// has it. A comment on it stays here: the hub gets its type and its Base64.
int add(const QStringList &words, const QCommandLineParser &parser) {
    const auto key = SshKey::parse(words.last());
    if (!key)
        return CliOutput::fail(Failure(Failure::Code::HubBadObserverKey).text());
    const auto host = hubMeant(words.size() == 2 ? words.first() : QString());
    if (!host)
        return CliOutput::fail(host.error());
    QJsonObject request{{"request", "observer-add"}, {"key", SshKey::line(*key)}, {"titles", parser.isSet(u"titles"_s)}};
    if (parser.isSet(u"library"_s))
        request.insert("library"_L1, parser.value(u"library"_s));
    const auto answer = HubLinks().observers(*host, request);
    if (!answer)
        return CliOutput::fail(answer.error().text());
    if (parser.isSet(u"json"_s)) {
        CliOutput::printJson(*answer);
        return 0;
    }
    const QJsonObject observer = answer->value("observer"_L1).toObject();
    CliOutput::print(stdout, u"The observer is added to the hub at %1. It may read the hub's report and nothing else, with the reading "
                             "of %2, %3."_s.arg(*host, observer["library"_L1].toString(),
                                                observer["titles"_L1].toBool() ? u"titles and the current book's cover included"_s
                                                                               : u"without titles or covers"_s));
    CliOutput::print(stdout, u"Its key: %1"_s.arg(observer["fingerprint"_L1].toString()));
    const QJsonArray hostKeys = answer->value("host_keys"_L1).toArray();
    CliOutput::print(stdout, hostKeys.isEmpty()
                                 ? u"The hub couldn't read its ssh host key. On the hub, ssh-keygen -lf on its sshd's public host key "
                                   "shows the fingerprint for the observer to pin."_s
                                 : u"Give the observer the hub's address as ssh reaches it, and have it pin the hub's host key:"_s);
    for (const auto &hostKey : hostKeys)
        CliOutput::print(stdout, u"  %1 %2"_s.arg(hostKey["type"_L1].toString(), hostKey["fingerprint"_L1].toString()));
    CliOutput::print(stdout, u"Update Omabook on every computer that syncs with this hub: an older one may not say what its plugins "
                             "keep private, and those books would count in the report (docs/hub-report.md)."_s);
    return 0;
}

int list(const QStringList &words, const QCommandLineParser &parser) {
    const auto asked = askHub(words.value(0), {{"request", "observers"}});
    if (!asked)
        return CliOutput::fail(asked.error());
    const QJsonArray observers = asked->answer.value("observers"_L1).toArray();
    if (parser.isSet(u"json"_s)) {
        CliOutput::printJson(observers);
        return 0;
    }
    if (observers.isEmpty())
        CliOutput::print(stdout, (asked->host.isEmpty() ? u"This hub"_s : u"The hub at "_s + asked->host) + u" has no observers."_s);
    for (const auto &observer : observers)
        CliOutput::print(stdout, u"  "_s + described(observer.toObject()));
    return 0;
}

// `remove [<host>] <fingerprint>`.
int remove(const QStringList &words) {
    const auto asked =
        askHub(words.size() == 2 ? words.first() : QString(), {{"request", "observer-remove"}, {"fingerprint", words.last()}});
    if (!asked)
        return CliOutput::fail(asked.error());
    CliOutput::print(stdout, u"The observer %1 is removed from %2: it is refused from now on. A report being sent to it already is sent "
                             "to its end, and an ssh connection it holds open stays open until it ends (docs/hub-report.md says how to "
                             "close it)."_s.arg(words.last(), asked->hub()));
    return 0;
}

// An observer's key's forced command (HubObserve), as the observer whose key
// has `fingerprint`.
int observe(const QString &fingerprint) {
    // However slowly it is read from or written to, it ends: the kernel stops it.
    std::ignore = ::alarm(static_cast<unsigned>(HubObserve::longest.count())); // none was set before
    const HubPlace place = HubPlace::usual();
    // What it refuses is in the hub's log and only there.
    Log::install(u"hub"_s, place.state());
    const auto answered = [](const HubObserve::Answer &answer) {
        CliOutput::print(stdout, QString::fromUtf8(QJsonDocument(answer.line).toJson(QJsonDocument::Compact)));
        return answer.code;
    };
    const auto refuse = [&](const QString &code, const QString &logged) {
        // One line an hour for each observer, so its refusals don't push the log's history out.
        if (const auto unwritten = HubObserve::toLog(place.state(), fingerprint, QDateTime::currentDateTimeUtc()))
            qCWarning(lcHub).noquote() << "The observer's key" << HubSession::shown(fingerprint)
                                       << logged + u": refused."_s
                                              + (*unwritten > 0 ? u" Refused %1 more times since the last such line."_s.arg(*unwritten)
                                                                : QString());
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

bool isHubObserveAlone(const QStringList &given) {
    return given.value(1) == u"hub"_s && given.value(2) == u"observe"_s && !HelpRequest::asked(given);
}

int runHubObserveAlone(int &argc, char **argv, const QStringList &given) {
    // Before there is an application, which may have something to say as it starts: its standard error goes back to
    // the client.
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &) {});
    const QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(u"omabook"_s);
    // As a key's line writes it, and no other way.
    if (given.size() != 5 || given.at(3) != u"--key"_s) {
        CliOutput::print(stdout, QString::fromUtf8(QJsonDocument(HubObserve::refusal(u"only-report"_s)).toJson(QJsonDocument::Compact)));
        return 1;
    }
    return observe(given.at(4));
}

QString observersLeftNote(const QStringList &fingerprints, const QString &host) {
    if (fingerprints.isEmpty())
        return {};
    return u"It had added these observers, which still read the hub's report: %1. omabook hub observer remove %2<fingerprint> "
           "removes one."_s.arg(fingerprints.join(u", "_s), host.isEmpty() ? QString() : host + u' ');
}

int runHubObserverCommand(const QString &what, const QStringList &words, const QCommandLineParser &parser) {
    // `observe` is run alone (isHubObserveAlone): reaching here, it was not asked as a key's line asks it.
    if (what == u"observe"_s)
        return CliOutput::fail(parser.helpText().trimmed());
    const QString verb = words.value(0);
    const QStringList rest = words.mid(1);
    if (verb == u"add"_s && (rest.size() == 1 || rest.size() == 2))
        return add(rest, parser);
    if (verb == u"list"_s && rest.size() <= 1)
        return list(rest, parser);
    if (verb == u"remove"_s && (rest.size() == 1 || rest.size() == 2))
        return remove(rest);
    return CliOutput::fail(parser.helpText().trimmed());
}
