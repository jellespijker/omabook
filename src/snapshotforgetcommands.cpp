#include "snapshotforgetcommands.h"

#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cstdio>
#include <optional>
#include <print>
#include <ranges>
#include <tuple>

#include "settings.h"
#include "snapshotforgetting.h"
#include "snapshotrestore.h"
#include "snapshots.h"

namespace {

using namespace Qt::StringLiterals;

void printLine(FILE *stream, const QString &text) {
    std::println(stream, "{}", qPrintable(text));
    std::ignore = fflush(stream); // Nothing better to do when the terminal is gone.
}

[[nodiscard]] QString placeText(const QString &place) { return place == SnapshotForgetting::here ? u"here"_s : place; }

[[nodiscard]] QJsonObject toJson(const SnapshotForgetting::Plan &plan, const SnapshotForgetting::Forgotten *forgotten) {
    QJsonArray places;
    for (const SnapshotForgetting::AtPlace &at : plan.places) {
        QJsonArray snapshots;
        for (const Restic::Snapshot &snapshot : at.snapshots)
            snapshots << SnapshotRestore::toJson(snapshot);
        QJsonObject place{{u"place"_s, at.place}, {u"snapshots"_s, snapshots}, {u"reached"_s, !at.unreached}};
        if (const std::optional<Failure> &why = at.unreached; why.has_value())
            place.insert(u"error"_s, why->text());
        places << place;
    }
    QJsonObject answer{{u"dry_run"_s, forgotten == nullptr}, {u"places"_s, places}};
    if (forgotten != nullptr) {
        QJsonArray notReached;
        for (const SnapshotForgetting::NotReached &one : forgotten->notReached)
            notReached << QJsonObject{{u"place"_s, one.place}, {u"error"_s, one.why.text()}};
        answer.insert(u"forgotten"_s, QJsonArray::fromStringList(forgotten->reached));
        answer.insert(u"not_reached"_s, notReached);
    }
    return answer;
}

void printPlan(const SnapshotForgetting::Plan &plan) {
    for (const SnapshotForgetting::AtPlace &at : plan.places) {
        if (const std::optional<Failure> &why = at.unreached; why.has_value())
            printLine(stdout, u"%1, not reached now (%2); there, any of these it holds:"_s.arg(at.place, why->text()));
        else
            printLine(stdout, u"%1:"_s.arg(placeText(at.place)));
        for (const Restic::Snapshot &snapshot : at.snapshots) {
            const QJsonObject json = SnapshotRestore::toJson(snapshot);
            printLine(stdout, u"  %1  %2  %3 (%4)"_s.arg(snapshot.time.toString(u"yyyy-MM-dd HH:mm"_s), snapshot.shortId(),
                                                         json.value("kind"_L1).toString(), json.value("reason"_L1).toString()));
        }
    }
}

// What is said once it is done: each place forgotten at, and each not reached.
int printForgotten(const SnapshotForgetting::Forgotten &forgotten) {
    for (const QString &place : forgotten.reached)
        printLine(stdout, u"Forgotten %1, and the room only they took given back."_s.arg(placeText(place)));
    for (const SnapshotForgetting::NotReached &one : forgotten.notReached)
        printLine(stderr, u"Not forgotten %1: %2"_s.arg(placeText(one.place), one.why.text()));
    if (std::ranges::any_of(forgotten.notReached, [](const auto &one) { return one.place != SnapshotForgetting::here; }))
        printLine(stderr,
                  u"They are forgotten there at night once it is reached; omabook snapshot status says what is still kept where."_s);
    return forgotten.notReached.isEmpty() ? 0 : 1;
}

} // namespace

int runSnapshotForgetCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription(
        u"Forgets the snapshots you choose, by their id (omabook snapshot list lists them; a short id will do). Shows what "
        "would go first, and forgets nothing until told --yes; then they are gone, and the room only they took is given back. "
        "Nothing brings a forgotten snapshot back. The newest snapshot of a library in use always stays. They are forgotten at "
        "each destination that holds a copy too; one not reached keeps them until the nightly run reaches it."_s);
    parser.addHelpOption();
    parser.addPositionalArgument(u"forget"_s, u"forget, then the ids of the snapshots to forget."_s, u"forget <id…>"_s);
    parser.addOption({u"yes"_s, u"Forget them; without it, only what would go is shown."_s});
    parser.addOption({u"json"_s, u"Print the result as JSON."_s});
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = u"omabook snapshot"_s;
    parser.process(rest);
    const QStringList ids = parser.positionalArguments().mid(1);
    if (ids.isEmpty()) {
        printLine(stderr, parser.helpText().trimmed());
        return 1;
    }
    const SnapshotPlace place = SnapshotPlace::here();
    const QStringList inUse = Settings().libraries()
                              | std::views::transform([](const QString &root) { return Snapshots::libraryTagOf(root); })
                              | std::ranges::to<QStringList>();
    const SnapshotForgetting forgetting(place, inUse);
    const auto plan = forgetting.plan({.ids = ids});
    if (!plan) {
        printLine(stderr, plan.error().text());
        return 1;
    }
    const bool json = parser.isSet(u"json"_s);
    if (!parser.isSet(u"yes"_s)) {
        if (json) {
            printLine(stdout, QString::fromUtf8(QJsonDocument(toJson(*plan, nullptr)).toJson(QJsonDocument::Indented)).trimmed());
            return 0;
        }
        printLine(stdout, u"Would forget:"_s);
        printPlan(*plan);
        printLine(stdout, u"\nNothing is forgotten yet: add --yes to forget them. Nothing brings a forgotten snapshot back."_s);
        return 0;
    }
    const auto forgotten =
        forgetting.forget(*plan, [] { printLine(stderr, u"A snapshot is being taken; forgetting waits until it is done."_s); });
    if (!forgotten) {
        printLine(stderr, forgotten.error().text());
        return 1;
    }
    if (json) {
        printLine(stdout, QString::fromUtf8(QJsonDocument(toJson(*plan, &*forgotten)).toJson(QJsonDocument::Indented)).trimmed());
        return forgotten->notReached.isEmpty() ? 0 : 1;
    }
    return printForgotten(*forgotten);
}

void printForgetPlan(const SnapshotForgetting::Plan &plan) { printPlan(plan); }
