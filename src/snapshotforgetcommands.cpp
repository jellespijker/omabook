#include "snapshotforgetcommands.h"

#include <QCommandLineParser>
#include <QDateTime>
#include <QJsonObject>
#include <QLocale>
#include <algorithm>
#include <cstdio>
#include <expected>
#include <optional>
#include <ranges>

#include "clioutput.h"
#include "hublinks.h"
#include "libraryuse.h"
#include "settings.h"
#include "snapshotforgetting.h"
#include "snapshots.h"

namespace {

using namespace Qt::StringLiterals;
using CliOutput::print;

[[nodiscard]] QString snapshotLine(const QJsonObject &snapshot) {
    return u"  %1  %2  %3 (%4)"_s.arg(QDateTime::fromString(snapshot["time"_L1].toString(), Qt::ISODate).toString(u"yyyy-MM-dd HH:mm"_s),
                                      snapshot["id"_L1].toString().left(8), snapshot["kind"_L1].toString(),
                                      snapshot["reason"_L1].toString());
}

// What is said once it is done: each place forgotten at, and each not reached.
int printForgotten(const QJsonObject &answer) {
    const QJsonArray notReached = answer["not_reached"_L1].toArray();
    for (const auto &place : answer["forgotten"_L1].toArray())
        print(stdout, u"Forgotten %1, and the room only they took given back."_s.arg(place.toString()));
    for (const auto &one : notReached)
        print(stderr, u"Not forgotten %1: %2"_s.arg(one["place"_L1].toString(), one["error"_L1].toString()));
    if (std::ranges::any_of(notReached, [](const QJsonValue &one) { return !one["here"_L1].toBool(); }))
        print(stderr, u"They are forgotten there at night once it is reached; omabook snapshot status says what is still kept where."_s);
    return notReached.isEmpty() ? 0 : 1;
}

// A plan, or what forgetting it did, as asked: JSON, the dry run, or what was done.
int printAnswer(const QJsonObject &answer, const QCommandLineParser &parser, const QString &where) {
    if (parser.isSet(u"json"_s)) {
        CliOutput::printJson(answer);
        return answer["not_reached"_L1].toArray().isEmpty() ? 0 : 1;
    }
    if (!answer["dry_run"_L1].toBool())
        return printForgotten(answer);
    print(stdout, where.isEmpty() ? u"Would forget:"_s : u"Would forget, of %1's own:"_s.arg(where));
    printForgetPlan(answer["places"_L1].toArray());
    print(stdout, u"\nNothing is forgotten yet: add --yes to forget them. Nothing brings a forgotten snapshot back."_s);
    return 0;
}

// Why a plan was refused, and why a hub that might keep the library couldn't be asked, as it is shown.
int refused(const Failure &why, const SnapshotForgetting::InUse &inUse) {
    print(stderr, why.text());
    if (why.code() == Failure::Code::SnapshotLibraryHubUnasked)
        for (const SnapshotForgetting::InUse::Unasked &one : inUse.unasked)
            print(stderr, u"  %1: %2"_s.arg(one.hub, one.why.text()));
    return 1;
}

// This computer's snapshots: in use are its libraries and those its hubs keep for the person's computers (LibraryUse).
int forgetHere(const QCommandLineParser &parser, const QStringList &ids, const QString &library) {
    const SnapshotForgetting::InUse inUse = LibraryUse::here(Settings().libraries());
    const SnapshotForgetting forgetting(SnapshotPlace::here(), inUse);
    const auto plan = library.isEmpty() ? forgetting.plan({.ids = ids}) : forgetting.plan(SnapshotForgetting::OfLibrary{.folder = library});
    if (!plan)
        return refused(plan.error(), inUse);
    if (!parser.isSet(u"yes"_s))
        return printAnswer(SnapshotForgetting::toJson(*plan), parser, {});
    const auto forgotten =
        forgetting.forget(*plan, [] { print(stderr, u"A snapshot is being taken; forgetting waits until it is done."_s); });
    if (!forgotten)
        return CliOutput::fail(forgotten.error().text());
    return printAnswer(SnapshotForgetting::toJson(*plan, *forgotten), parser, {});
}

// The hub's own snapshots (#438), asked of the hub at `named`, or the one this computer is linked to.
int forgetOnHub(const QCommandLineParser &parser, const QStringList &ids, const QString &named) {
    const HubLinks links;
    const auto host = links.meant(named);
    if (!host)
        return CliOutput::fail(host.error().text());
    const auto answer = links.ask(*host, {{u"request"_s, u"snapshots-forget"_s},
                                          {u"snapshots"_s, QJsonArray::fromStringList(ids)},
                                          {u"dry_run"_s, !parser.isSet(u"yes"_s)}});
    if (!answer)
        return CliOutput::fail(answer.error().text());
    return printAnswer(*answer, parser, u"the hub at "_s + *host);
}

// The hub named after --hub=, taken out of `arguments` so the parser sees --hub alone.
[[nodiscard]] QString hubNamed(QStringList &arguments) {
    for (QString &argument : arguments)
        if (argument.startsWith("--hub="_L1)) {
            const QString host = argument.mid(6);
            argument = u"--hub"_s;
            return host;
        }
    return {};
}

} // namespace

int runSnapshotForgetCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription(
        u"Forgets the snapshots you choose, by their id (omabook snapshot list lists them; a short id will do). Shows what "
        "would go first, and roughly the room it gives back, and forgets nothing until told --yes; then they are gone, and the "
        "room only they took is given back. Nothing brings a forgotten snapshot back. The newest snapshot of a library in use, "
        "here or by your other computers as your hubs know them, always stays. They are forgotten at each destination that "
        "holds a copy too; one not reached keeps them until the nightly run reaches it. With --library, every snapshot of a "
        "library no longer in use goes, its newest too. With --hub, the hub's own snapshots instead."_s);
    parser.addHelpOption();
    parser.addPositionalArgument(u"forget"_s, u"forget, then the ids of the snapshots to forget."_s,
                                 u"forget <id…> | --library <folder>"_s);
    parser.addOption({u"library"_s,
                      u"Every snapshot of the library in this folder instead, once no computer of yours uses it: not one of this "
                      "computer's libraries, nor kept on a hub it is linked to for your computers."_s,
                      u"folder"_s});
    parser.addOption({u"hub"_s, u"The hub's own snapshots, by their ids (omabook hub status <host> says how they stand): of the hub "
                                "this computer is linked to, or with --hub=<host> the one at that host."_s});
    parser.addOption({u"yes"_s, u"Forget them; without it, only what would go is shown."_s});
    parser.addOption({u"json"_s, u"Print the result as JSON."_s});
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = u"omabook snapshot"_s;
    const QString hub = hubNamed(rest);
    parser.process(rest);
    const QStringList ids = parser.positionalArguments().mid(1);
    const QString library = parser.value(u"library"_s);
    if (ids.isEmpty() == library.isEmpty() || (parser.isSet(u"hub"_s) && !library.isEmpty()))
        return CliOutput::fail(parser.helpText().trimmed());
    return parser.isSet(u"hub"_s) ? forgetOnHub(parser, ids, hub) : forgetHere(parser, ids, library);
}

void printForgetPlan(const QJsonArray &places) {
    for (const auto &value : places) {
        const QJsonObject at = value.toObject();
        const QString place = at["place"_L1].toString();
        if (!at["reached"_L1].toBool(true))
            print(stdout, u"%1, not reached now (%2); there, any of these it holds:"_s.arg(place, at["error"_L1].toString()));
        else if (at.contains("freed"_L1))
            print(stdout, u"%1, giving back about %2:"_s.arg(place, QLocale::c().formattedDataSize(at["freed"_L1].toInteger(), 1)));
        else
            print(stdout, u"%1:"_s.arg(place));
        for (const auto &snapshot : at["snapshots"_L1].toArray())
            print(stdout, snapshotLine(snapshot.toObject()));
    }
}

void printUnfinishedForgets(const QJsonArray &unfinished) {
    if (unfinished.isEmpty())
        return;
    print(stdout, u"\nForgotten, but still kept where they weren't reached (forgotten there at night once they are):"_s);
    for (const auto &at : unfinished)
        for (const auto &snapshot : at["snapshots"_L1].toArray())
            print(stdout, u"  %1: %2"_s.arg(at["place"_L1].toString(), snapshotLine(snapshot.toObject()).trimmed()));
}
