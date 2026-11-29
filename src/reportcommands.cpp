#include "reportcommands.h"

#include <QCommandLineParser>
#include <QJsonDocument>
#include <QJsonObject>
#include <print>

#include "reportconfig.h"
#include "reportstore.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

void say(const QString &text) { std::println("{}", text.toStdString()); }

[[nodiscard]] int refuse(const QString &why) {
    std::println(stderr, "{}", why.toStdString());
    return 1;
}

// Why none are sent, for the line that says so.
[[nodiscard]] QString because(Reports::Why why) {
    switch (why) {
    case Reports::Why::On:
        return {};
    case Reports::Why::NoReportsVariable:
        return u"OMABOOK_NO_REPORTS is set"_s;
    case Reports::Why::DoNotTrack:
        return u"DO_NOT_TRACK is set"_s;
    case Reports::Why::ConfigUnreadable:
        return u"config.json can't be read"_s;
    case Reports::Why::Config:
        return u"they are turned off (omabook reports on turns them on)"_s;
    case Reports::Why::NoAddress:
        return u"this build has no address to send them to"_s;
    case Reports::Why::WrongAddress:
        return u"the address this build was given isn't one in Sentry's EU region"_s;
    case Reports::Why::TestRun:
        return u"this is a test run"_s;
    }
    return {};
}

[[nodiscard]] QString word(Reports::Why why) {
    static const QStringList words{u"on"_s,         u"environment"_s, u"do-not-track"_s,  u"config-unreadable"_s,
                                   u"turned-off"_s, u"no-address"_s,  u"wrong-address"_s, u"test-run"_s};
    return words.value(static_cast<int>(why));
}

constexpr auto holds = "A report holds Omabook's, the system's and Qt's versions, the crash's stack, the part of Omabook and a "
                       "message with only its own technical words left in, what the log said just before in the same way, a "
                       "plugin's name where it is one of the registry's, and a random id of this install. Each start is reported "
                       "too, of commands at most one a day: the release, when it started, how long it ran, whether it ended well, "
                       "crashed or logged an error, and that id. Never book text, titles, authors, file names, notes, questions or "
                       "answers, plugin data, your or the computer's name, paths, addresses or keys. omabook help reports says more.";

int status(const Settings &settings, bool json) {
    const Reports::Build build = Reports::thisBuild();
    const Reports::Why why = Reports::decide(build, settings.file(), Reports::asStarted());
    const bool canSend = Reports::parseDsn(build.dsn).has_value();
    const bool sending = why == Reports::Why::On && settings.reportsTold();
    if (json) {
        const QJsonObject result{{"setting"_L1, settings.reports()},
                                 {"sending"_L1, sending},
                                 {"build_can_send"_L1, canSend},
                                 {"told"_L1, settings.reportsTold()},
                                 {"why_off"_L1, why == Reports::Why::On ? QString() : word(why)},
                                 {"folder"_L1, Reports::Store::usualFolder()}};
        say(QString::fromUtf8(QJsonDocument(result).toJson()).trimmed());
        return 0;
    }
    say(u"Reports are %1 in the settings."_s.arg(settings.reports() ? u"on"_s : u"off"_s));
    if (!canSend)
        say(u"This build of Omabook sends none: it has no address to send them to."_s);
    else if (why != Reports::Why::On)
        say(u"None are sent: %1."_s.arg(because(why)));
    else if (!sending)
        say(u"Nothing is sent yet: sending begins after the run that first tells you what is sent, or once you say omabook reports on."_s);
    else
        say(u"They are sent to Sentry, in the EU."_s);
    say(QString::fromLatin1(holds));
    return 0;
}

int choose(Settings &settings, bool on) {
    const int unsaved = Settings::unsaved();
    // Turned off, nothing that waited is sent; turned on again, nothing that was left meanwhile either.
    if (!on || !settings.reports())
        Reports::Store(Reports::Store::usualFolder()).forget();
    settings.setReports(on);
    const bool canSend = Reports::parseDsn(Reports::thisBuild().dsn).has_value();
    // Said here what is sent, to whoever asks for it; a build that sends nothing says it at a later start of one that does.
    if (on && canSend)
        settings.setReportsTold(true);
    if (Settings::unsaved() != unsaved)
        return 1; // said by what ran the command
    if (!on) {
        say(u"Reports are off."_s);
        return 0;
    }
    say(u"Reports are on."_s);
    if (!canSend)
        say(u"This build of Omabook sends none: it has no address to send them to."_s);
    else
        say(QString::fromLatin1(holds));
    return 0;
}

int showLast(bool json) {
    const QString last = QString::fromUtf8(Reports::Store(Reports::Store::usualFolder()).last());
    if (json)
        say(QString::fromUtf8(QJsonDocument(QJsonObject{{"last"_L1, last}}).toJson()).trimmed());
    else if (last.isEmpty())
        std::println(stderr, "No report has been sent from this computer.");
    else
        say(last.trimmed());
    return 0;
}

} // namespace

int runReportsCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription(
        "Reports of crashes, errors and starts: whether they are sent, on or off, what the last one held, and a new id for this install. "
        "OMABOOK_NO_REPORTS=1 and DO_NOT_TRACK=1 turn them off too.");
    parser.addHelpOption();
    parser.addOption({"show-last", "Print exactly what the last report held."});
    parser.addOption({"reset-id", "Give this install a new random id, unrelated to the old one."});
    parser.addOption({"json", "Print the result as JSON."});
    parser.addOption({"library", "Taken as every command takes it; reports are of this install, not of a library.", "folder"});
    parser.addPositionalArgument("what", "on, off or status (the default).", "[on|off|status]");
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = u"omabook reports"_s;
    parser.process(rest);
    const QStringList words = parser.positionalArguments();
    const QString what = words.value(0, u"status"_s);
    const bool json = parser.isSet("json");
    if (words.size() > 1 || !QStringList{u"on"_s, u"off"_s, u"status"_s}.contains(what))
        return refuse(u"omabook reports takes on, off or status."_s);
    if ((parser.isSet("show-last") || parser.isSet("reset-id")) && !words.isEmpty())
        return refuse(u"--show-last and --reset-id stand alone."_s);
    if (parser.isSet("reset-id")) {
        Reports::Store(Reports::Store::usualFolder()).resetId();
        say(json ? u"{\"reset\": true}"_s : u"This install has a new id."_s);
    }
    if (parser.isSet("show-last"))
        return showLast(json);
    if (parser.isSet("reset-id"))
        return 0;
    Settings settings;
    return what == "status"_L1 ? status(settings, json) : choose(settings, what == "on"_L1);
}
