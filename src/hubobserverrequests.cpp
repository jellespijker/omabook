#include "hubobserverrequests.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>
#include <expected>

#include "hubobservers.h"
#include "hubrequests.h"
#include "log.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QJsonObject succeeded(QJsonObject answer) {
    answer.insert("ok"_L1, true);
    return answer;
}

// As the owner is told of one: never its key.
[[nodiscard]] QJsonObject shown(const HubObservers::Observer &observer) {
    return {{"fingerprint", observer.fingerprint},
            {"library", observer.library},
            {"titles", observer.titles},
            {"added", observer.added.toString(Qt::ISODate)},
            {"added_by", observer.addedBy}};
}

[[nodiscard]] QJsonObject listed(const HubObservers &observers) {
    const auto kept = observers.kept();
    if (!kept)
        return HubRequests::refusal(kept.error());
    QJsonArray list;
    for (const HubObservers::Observer &observer : *kept)
        list.append(shown(observer));
    return succeeded({{"observers", list}});
}

// The name of the library asked for among those the hub keeps, its one when
// none is named; or the daemon's refusal as it gave it.
[[nodiscard]] std::expected<QString, QJsonObject> libraryFor(const QString &asked, const HubObserverRequests::Relay &relay) {
    const QJsonObject status = QJsonDocument::fromJson(relay(R"({"request":"status"})")).object();
    if (!status.value("ok"_L1).toBool())
        return std::unexpected(status.isEmpty() ? HubRequests::refusal(Failure(Failure::Code::HubBadRequest)) : status);
    QStringList names;
    for (const auto &library : status.value("libraries"_L1).toArray())
        names << library["name"_L1].toString();
    if (asked.isEmpty()) {
        if (names.size() == 1)
            return names.first();
        return std::unexpected(
            HubRequests::refusal(Failure(names.isEmpty() ? Failure::Code::HubNoSuchLibrary : Failure::Code::HubLibraryUnnamed, {asked})));
    }
    if (!names.contains(asked))
        return std::unexpected(HubRequests::refusal(Failure(Failure::Code::HubNoSuchLibrary, {asked.left(120)})));
    return asked;
}

[[nodiscard]] QJsonObject add(const QJsonObject &asked, HubObservers &observers, const HubObserverRequests::Relay &relay,
                              const QString &by) {
    const QJsonValue key = asked.value("key"_L1);
    const QJsonValue library = asked.value("library"_L1);
    const QJsonValue titles = asked.value("titles"_L1);
    // Titles go out only for a plain true: nothing else is read as one.
    if (!key.isString() || !(library.isString() || library.isUndefined()) || !(titles.isBool() || titles.isUndefined()))
        return HubRequests::refusal(Failure(Failure::Code::HubBadRequest));
    const auto named = libraryFor(library.toString(), relay);
    if (!named)
        return named.error();
    const auto added = observers.add({.key = key.toString(), .library = *named, .titles = titles.toBool(), .by = by});
    if (!added)
        return HubRequests::refusal(added.error());
    qCInfo(lcHub).noquote() << by << "added an observer:" << added->fingerprint << "reading" << added->library;
    QJsonArray hostKeys;
    for (const HubObservers::HostKey &host : observers.hostKeys())
        hostKeys.append(QJsonObject{{"type", host.type}, {"fingerprint", host.fingerprint}});
    return succeeded({{"observer", shown(*added)}, {"host_keys", hostKeys}});
}

[[nodiscard]] QJsonObject remove(const QJsonObject &asked, HubObservers &observers, const QString &by) {
    const auto gone = observers.remove(asked.value("fingerprint"_L1).toString());
    if (!gone)
        return HubRequests::refusal(gone.error());
    qCInfo(lcHub).noquote() << "The observer" << gone->fingerprint
                            << (gone->addedBy.isEmpty() ? u"was removed"_s : u"that "_s + gone->addedBy + u" added was removed"_s)
                            << u"by "_s + (by.isEmpty() ? u"the hub itself"_s : by) + u": its key is gone."_s;
    return succeeded({{"observer", shown(*gone)}});
}

} // namespace

const QStringList &HubObserverRequests::names() {
    static const QStringList names{u"observer-add"_s, u"observer-remove"_s, u"observers"_s};
    return names;
}

QJsonObject HubObserverRequests::answer(const QJsonObject &asked, HubObservers observers, const Relay &relay, const QString &by) {
    const QString name = asked.value("request"_L1).toString();
    if (name == u"observer-add"_s)
        return add(asked, observers, relay, by);
    if (name == u"observer-remove"_s)
        return remove(asked, observers, by);
    return listed(observers);
}
