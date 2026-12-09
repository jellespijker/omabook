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

// The hub's answer to `request`, over this computer's session with it; refused by a hub from before its stores were listed.
[[nodiscard]] std::expected<QJsonObject, QString> ask(const QString &host, const QJsonObject &request) {
    const auto session = HubLinks().open(host);
    if (!session)
        return std::unexpected(session.error().text());
    if (!(*session)->takes(request.value("request"_L1).toString()))
        return std::unexpected(Failure(Failure::Code::HubNoStores, {host}).text());
    const QJsonObject answer = QJsonDocument::fromJson((*session)->ask(QJsonDocument(request).toJson(QJsonDocument::Compact))).object();
    if (!answer.value("ok"_L1).toBool())
        return std::unexpected(answer.isEmpty() ? Failure(Failure::Code::HubSessionEnded, {host}).text()
                                                : Failure::said(answer.value("error"_L1).toString()).text());
    return answer;
}

[[nodiscard]] QString named(const QJsonObject &store) { return store["computer"_L1].toString() + u'/' + store["name"_L1].toString(); }

[[nodiscard]] QString described(const QJsonObject &store) {
    const QDateTime written = QDateTime::fromString(store["written"_L1].toString(), Qt::ISODate);
    return u"%1  %2, last written %3"_s.arg(named(store), QLocale::c().formattedDataSize(store["size"_L1].toInteger(), 1),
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
int remove(const QString &host, const QJsonArray &stores, const QString &which, bool yes) {
    const auto found = std::ranges::find_if(stores, [&which](const QJsonValue &store) { return named(store.toObject()) == which; });
    if (found == stores.end())
        return CliOutput::fail(Failure(Failure::Code::HubNoSuchStore, {which.left(130)}).text());
    const QJsonObject store = found->toObject();
    if (!yes) {
        CliOutput::print(stdout, u"Would remove the snapshots the hub at %1 keeps as %2, all of them: %3. Nothing brings them back, and "
                                 "a restore of %4 from that hub is no longer possible. Nothing is removed yet: run it again with --yes "
                                 "to remove them."_s.arg(host, which, described(store), store["computer"_L1].toString()));
        return 0;
    }
    const auto gone = ask(host, {{"request", "store-remove"}, {"computer", store["computer"_L1]}, {"name", store["name"_L1]}});
    if (!gone)
        return CliOutput::fail(gone.error());
    CliOutput::print(stdout, u"The snapshots the hub at %1 kept as %2 are removed (%3)."_s.arg(
                                 host, which, QLocale::c().formattedDataSize(gone->value("store"_L1)["size"_L1].toInteger(), 1)));
    return 0;
}

} // namespace

bool isHubStoreCommand(const QString &what) { return what == u"stores"_s; }

int runHubStoreCommand(const QStringList &words, const QCommandLineParser &parser) {
    const QString which = parser.value(u"remove"_s);
    if (words.size() > 1 || (parser.isSet(u"remove"_s) && which.count(u'/') != 1) || (parser.isSet(u"yes"_s) && which.isEmpty()))
        return CliOutput::fail(parser.helpText().trimmed());
    const auto host = hubMeant(words.value(0));
    if (!host)
        return CliOutput::fail(host.error());
    const auto listed = ask(*host, {{"request", "stores"}});
    if (!listed)
        return CliOutput::fail(listed.error());
    const QJsonArray stores = listed->value("stores"_L1).toArray();
    if (parser.isSet(u"remove"_s))
        return remove(*host, stores, which, parser.isSet(u"yes"_s));
    return list(*host, stores, parser);
}
