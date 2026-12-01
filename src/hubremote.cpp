#include "hubremote.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <optional>
#include <tuple>
#include <utility>

#include "hublinks.h"
#include "hubsync.h"
#include "library.h"
#include "log.h"
#include "person.h"
#include "pluginprivacy.h"
#include "scriptplugins.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

// What a plugin here keeps private is said in the library before anything of it
// goes anywhere, so the hub learns of the kind and leaves its books out of what
// it tells its observers (#127, #335). A sync that can't say it gives nothing,
// whether to a hub or to a computer that may sync with one. Why not, if so.
[[nodiscard]] std::optional<SyncSummary> keptBack(const Library &library, bool dryRun) {
    if (dryRun)
        return std::nullopt;
    const auto said = PluginPrivacy::record(library, ScriptPlugins::defaultFolder());
    if (said)
        return std::nullopt;
    SyncSummary refused;
    refused.error = said.error().text();
    return refused;
}

} // namespace

HubRemote::HubRemote(const QString &target, Ask ask)
    : Remote(target), m_ask(std::move(ask)), m_library(target.contains(u':') ? target.section(u':', 1).trimmed() : QString()) {}

HubRemote::~HubRemote() { end(); }

std::expected<QJsonObject, Failure> HubRemote::step(QJsonObject request) const {
    request.insert("request"_L1, u"sync"_s);
    if (!m_visit.isEmpty())
        request.insert("visit"_L1, m_visit);
    const QByteArray answered = m_ask(QJsonDocument(request).toJson(QJsonDocument::Compact));
    QJsonObject answer = QJsonDocument::fromJson(answered).object();
    if (answer.isEmpty())
        return std::unexpected(Failure(Failure::Code::HubSessionEnded, {host()}));
    // A library not paired with the hub's is said as here (#217): worded in the window's language, and pairable.
    if (answer.contains("unpaired"_L1))
        return std::unexpected(Failure(Failure::Code::HubSyncNotPaired, {answer.value("unpaired"_L1).toString()}));
    if (!answer.value("ok"_L1).toBool())
        return std::unexpected(Failure::said(answer.value("error"_L1).toString()));
    return answer;
}

std::expected<void, Failure> HubRemote::begin(const Library &library, bool dryRun, bool pair) {
    const auto begun = step({{"step", "begin"},
                             {"library", m_library},
                             {"format", library.formatVersion()},
                             {"dry_run", dryRun},
                             {"device", Spaces::deviceId(library)},
                             {"pair", pair}});
    if (!begun)
        return std::unexpected(begun.error());
    m_visit = begun->value("visit"_L1).toString();
    return {};
}

void HubRemote::end() {
    if (m_visit.isEmpty())
        return;
    std::ignore = step({{"step", "end"}}); // over either way: the hub lets an idle one go
    m_visit.clear();
}

Remote::Result HubRemote::omabook(const QStringList &arguments, [[maybe_unused]] const QString &inputFile) const {
    const auto answered = step({{"step", "omabook"}, {"arguments", QJsonArray::fromStringList(arguments)}});
    if (!answered)
        return {.code = 1, .output = {}, .error = answered.error().text()};
    const QJsonValue answer = answered->value("answer"_L1);
    return {.code = 0,
            .output = answer.isArray() ? QJsonDocument(answer.toArray()).toJson() : QJsonDocument(answer.toObject()).toJson(),
            .error = {}};
}

Remote::Result HubRemote::run(const QString &command, [[maybe_unused]] const QString &inputFile,
                              [[maybe_unused]] const QString &outputFile) const {
    return {.code = -1, .output = {}, .error = Failure(Failure::Code::HubSyncRefused, {command.left(120)}).text()};
}

bool HubRemote::fetch(const QString &remoteFile, const QString &localFile) const {
    QFile local(localFile);
    if (!local.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    qint64 at = 0;
    while (true) {
        const auto piece = step({{"step", "fetch"}, {"file", remoteFile}, {"at", at}});
        const QByteArray data = piece ? QByteArray::fromBase64(piece->value("data"_L1).toString().toLatin1()) : QByteArray();
        if (!piece || local.write(data) != data.size() || (data.isEmpty() && at < piece->value("size"_L1).toInteger())) {
            local.remove();
            return false;
        }
        at += data.size();
        if (at >= piece->value("size"_L1).toInteger())
            return true;
    }
}

std::expected<void, QString> HubRemote::send(const QString &localFile, const QString &remoteFile) const {
    QFile local(localFile);
    if (!local.open(QIODevice::ReadOnly))
        return std::unexpected(Failure(Failure::Code::FileUnreadable, {local.errorString()}).text());
    // Every file is put once at least, so an empty one arrives too.
    for (qint64 at = 0; at == 0 || !local.atEnd();) {
        const QByteArray data = local.read(HubSync::piece);
        const auto put = step({{"step", "put"}, {"file", remoteFile}, {"at", at}, {"data", QString::fromLatin1(data.toBase64())}});
        if (!put)
            return std::unexpected(put.error().text());
        at += data.size();
        if (data.isEmpty())
            break;
    }
    return {};
}

std::expected<QString, QString> HubRemote::makeFolder() const {
    const auto made = step({{"step", "folder"}});
    if (!made)
        return std::unexpected(made.error().text());
    return made->value("folder"_L1).toString();
}

void HubRemote::dropFolder(const QString &folder) const {
    std::ignore = step({{"step", "drop"}, {"folder", folder}}); // the hub drops it with the sync, if not now
}

SyncSummary HubRemote::sync(Library &library, const QString &target, const Ask &ask, const Progress &progress, const SyncOptions &options) {
    if (auto refused = keptBack(library, options.dryRun))
        return *std::move(refused);
    // A session that ended before the sync did is a hub gone out of reach, not one that refused.
    bool ended = false;
    HubRemote hub(target, [&ask, &ended](const QByteArray &line) {
        QByteArray answer = ask(line);
        ended = ended || answer.isEmpty();
        return answer;
    });
    if (const auto begun = hub.begin(library, options.dryRun, options.pair); !begun) {
        SyncSummary refused;
        refused.dryRun = options.dryRun;
        refused.error = begun.error().text();
        if (begun.error().code() == Failure::Code::HubSyncNotPaired) {
            refused.unpairedThere = begun.error().arguments().value(0);
            refused.unpairedHere = QFileInfo(library.root()).fileName();
        }
        refused.unreached = ended;
        return refused;
    }
    SyncSummary summary = syncLibrary(library, hub, progress, options);
    hub.end();
    summary.unreached = ended && !summary.error.isEmpty();
    // What failed once the session was gone failed for that, whatever it seemed (#295): a plan the hub
    // never gave is not a hub too old to make one.
    if (summary.unreached)
        summary.error = Failure(Failure::Code::HubSessionEnded, {hub.host()}).text();
    return summary;
}

SyncSummary HubRemote::syncLinked(Library &library, const HubLinks &links, const QString &target, const Progress &progress,
                                  const SyncOptions &options) {
    const QString host = Remote(target).host();
    auto session = links.open(host);
    if (!session) {
        SyncSummary unreached;
        unreached.dryRun = options.dryRun;
        unreached.error = session.error().text();
        // A hub that took the key away, or can't hold it (#252), is for the person to see to; one out of reach is
        // tried again.
        unreached.unreached =
            session.error().code() != Failure::Code::HubNotLinked && session.error().code() != Failure::Code::HubKeyNotHeld;
        return unreached;
    }
    const auto person = [&library] { return library.person() == nullptr ? QString() : library.person()->id(); };
    const QString was = person();
    const SyncSummary summary =
        sync(library, target, [&session](const QByteArray &line) { return (*session)->ask(line); }, progress, options);
    // Paired with the hub just now: said at a hello of its own, so the person's other computers can link by it
    // without waiting for this one to ask the hub something again. Should it not get through, the next one says it.
    if (person() != was)
        if (const auto said = links.open(host); !said)
            qCWarning(lcSync).noquote() << "the hub was not told who this computer is now:" << said.error().text();
    return summary;
}

SyncSummary HubRemote::syncWith(Library &library, const QString &target, const Progress &progress, const SyncOptions &options,
                                const QStringList &ssh) {
    const HubLinks links;
    if (links.isLinked(Remote(target).host()))
        return syncLinked(library, links, target, progress, options);
    if (auto refused = keptBack(library, options.dryRun))
        return *std::move(refused);
    return syncLibrary(library, Remote(target, ssh).creating(options.createThere), progress, options);
}
