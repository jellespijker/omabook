#include "hubstorecommands.h"

#include <QCommandLineParser>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <algorithm>
#include <cstdio>
#include <expected>

#include "clioutput.h"
#include "failure.h"
#include "hublinks.h"
#include "hubstore.h"

using namespace Qt::StringLiterals;

namespace {

// The hub's answer to `request`, over this computer's session with it; refused by a hub from before its stores were listed.
[[nodiscard]] std::expected<QJsonObject, QString> ask(const QString &host, const QJsonObject &request) {
    return HubLinks().ask(host, request, Failure(Failure::Code::HubNoStores, {host})).transform_error(&Failure::text);
}

[[nodiscard]] QString described(const QJsonObject &store) {
    const QDateTime written = QDateTime::fromString(store["written"_L1].toString(), Qt::ISODate);
    return u"%1  %2, last written %3"_s.arg(store["store"_L1].toString(), QLocale::c().formattedDataSize(store["size"_L1].toInteger(), 1),
                                            written.toLocalTime().toString(u"yyyy-MM-dd HH:mm"_s));
}

int list(const QString &host, const QJsonArray &stores, const QCommandLineParser &parser) {
    if (parser.isSet(u"json"_s)) {
        CliOutput::printJson(stores);
        return 0;
    }
    if (stores.isEmpty())
        CliOutput::print(stdout, u"The hub at %1 keeps no snapshots for other computers or hubs."_s.arg(host));
    for (const auto &store : stores)
        CliOutput::print(stdout, u"  "_s + described(store.toObject()));
    return 0;
}

// `--remove <computer>/<name>`: what would go, and with --yes, gone.
int remove(const QString &host, const QJsonArray &stores, const HubStore::Named &which, bool yes) {
    const auto found =
        std::ranges::find_if(stores, [&which](const QJsonValue &store) { return store["store"_L1].toString() == which.shown(); });
    if (found == stores.end())
        return CliOutput::fail(Failure(Failure::Code::HubNoSuchStore, {which.shown().left(130)}).text());
    const QJsonObject store = found->toObject();
    if (!yes) {
        CliOutput::print(stdout, u"Would remove the snapshots the hub at %1 keeps as %2, all of them: %3. Nothing brings them back, and "
                                 "a restore of %4 from that hub is no longer possible. Nothing is removed yet: run it again with --yes "
                                 "to remove them."_s.arg(host, which.shown(), described(store), which.computer));
        return 0;
    }
    const auto gone = ask(host, {{"request", "store-remove"}, {"computer", which.computer}, {"name", which.name}});
    if (!gone)
        return CliOutput::fail(gone.error());
    CliOutput::print(stdout, u"The snapshots the hub at %1 kept as %2 are removed (%3)."_s.arg(
                                 host, which.shown(), QLocale::c().formattedDataSize(gone->value("store"_L1)["size"_L1].toInteger(), 1)));
    return 0;
}

} // namespace

bool isHubStoreCommand(const QString &what) { return what == u"stores"_s; }

int runHubStoreCommand(const QStringList &words, const QCommandLineParser &parser) {
    const auto which = HubStore::Named::parse(parser.value(u"remove"_s));
    if (words.size() > 1 || (parser.isSet(u"remove"_s) && !which) || (parser.isSet(u"yes"_s) && !which))
        return CliOutput::fail(parser.helpText().trimmed());
    const auto host = HubLinks().meant(words.value(0));
    if (!host)
        return CliOutput::fail(host.error().text());
    const auto listed = ask(*host, {{"request", "stores"}});
    if (!listed)
        return CliOutput::fail(listed.error());
    const QJsonArray stores = listed->value("stores"_L1).toArray();
    if (which)
        return remove(*host, stores, *which, parser.isSet(u"yes"_s));
    return list(*host, stores, parser);
}
