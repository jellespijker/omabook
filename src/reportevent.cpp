#include "reportevent.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSysInfo>
#include <QUuid>
#include <algorithm>
#include <ranges>

using namespace Qt::StringLiterals;

namespace {

// `value` when it reads as `shape` says it may, else nothing: no field is sent
// as it came.
[[nodiscard]] QString as(const QString &shape, const QString &value) {
    const QRegularExpression whole(u"\\A(?:"_s + shape + u")\\z"_s);
    return whole.match(value).hasMatch() ? value : QString();
}

[[nodiscard]] QString oneOf(const QStringList &allowed, const QString &value, const QString &otherwise) {
    return allowed.contains(value) ? value : otherwise;
}

[[nodiscard]] QString level(const QString &value) {
    static const QStringList levels{u"debug"_s, u"info"_s, u"warning"_s, u"error"_s, u"fatal"_s};
    return oneOf(levels, value, u"error"_s);
}

[[nodiscard]] QString signalName(const QString &value) {
    static const QStringList signalsCaught{u"SIGSEGV"_s, u"SIGBUS"_s, u"SIGILL"_s, u"SIGFPE"_s, u"SIGABRT"_s};
    return oneOf(signalsCaught, value, {});
}

[[nodiscard]] QString plain(const QString &value) { return as(u"[A-Za-z0-9._ +-]{0,60}"_s, value); }
[[nodiscard]] QString imageName(const QString &value) { return as(u"[A-Za-z0-9._+-]{1,80}"_s, value); }
[[nodiscard]] QString buildIdOf(const QString &value) { return as(u"[0-9a-f]{8,64}"_s, value); }
[[nodiscard]] QString releaseOf(const QString &value) { return as(u"[A-Za-z0-9._@+-]{1,80}"_s, value); }
[[nodiscard]] QString environmentOf(const QString &value) { return as(u"[A-Za-z0-9._-]{1,40}"_s, value); }
[[nodiscard]] QString address(quint64 value) { return u"0x"_s + QString::number(value, 16); }
[[nodiscard]] QString stamp(const QDateTime &when) { return when.toUTC().toString(Qt::ISODateWithMs); }

// Only what there is: an empty value says nothing.
void put(QJsonObject &to, QLatin1StringView key, const QString &value) {
    if (!value.isEmpty())
        to.insert(key, value);
}

// Sentry reads a stack from the outermost to where it ended.
[[nodiscard]] QJsonArray stack(const QList<Reports::Frame> &frames) {
    QJsonArray result;
    for (const Reports::Frame &frame : frames | std::views::reverse) {
        QJsonObject said;
        if (frame.address != 0)
            said.insert("instruction_addr"_L1, address(frame.address));
        const QString file = ReportScrub::sourceFile(frame.file);
        put(said, "filename"_L1, file);
        if (!file.isEmpty())
            said.insert("lineno"_L1, frame.line);
        // A function is said for a line of Omabook's own source, and for an
        // address in a crash that the program's own symbols name.
        if (!file.isEmpty() || frame.address != 0)
            put(said, "function"_L1, ReportScrub::codeName(frame.function));
        if (!said.isEmpty())
            result.append(said);
    }
    return result;
}

[[nodiscard]] QJsonArray images(const QList<Reports::Image> &all) {
    QJsonArray result;
    for (const Reports::Image &image : all) {
        const QString id = buildIdOf(image.buildId);
        const QString name = imageName(image.name);
        if (id.isEmpty() && name.isEmpty())
            continue;
        QJsonObject said{{"type"_L1, "elf"_L1},
                         {"image_addr"_L1, address(image.start)},
                         {"image_size"_L1, static_cast<qint64>(image.end - std::min(image.start, image.end))}};
        put(said, "code_id"_L1, id);
        put(said, "debug_id"_L1, Reports::debugId(id));
        put(said, "code_file"_L1, name);
        result.append(said);
    }
    return result;
}

[[nodiscard]] QJsonArray crumbs(const QList<Reports::Crumb> &all, const ReportScrub::Place &place) {
    QJsonArray result;
    for (const Reports::Crumb &crumb : all) {
        const QString category = Reports::reportCategory(crumb.category);
        if (category.isEmpty())
            continue;
        QJsonObject said{{"timestamp"_L1, stamp(crumb.when)}, {"level"_L1, level(crumb.level)}, {"category"_L1, category}};
        const QString plugin = ReportScrub::plugin(crumb.plugin, place);
        // A plugin's own words are anyone's: that it spoke is all that is said.
        if (category == "plugins"_L1) {
            if (!plugin.isEmpty())
                said.insert("data"_L1, QJsonObject{{"plugin"_L1, plugin}});
        } else {
            put(said, "message"_L1, ReportScrub::text(crumb.message, place));
        }
        result.append(said);
    }
    return result;
}

[[nodiscard]] QJsonObject exception(const Reports::Event &event) {
    const QString signal = signalName(event.signal);
    const QString type = ReportScrub::codeName(event.exception);
    if (signal.isEmpty() && type.isEmpty())
        return {};
    const QString mechanism = type.isEmpty() ? u"signalhandler"_s : u"cpp_exception"_s;
    QJsonObject value{{"type"_L1, type.isEmpty() ? signal : type},
                      {"mechanism"_L1, QJsonObject{{"type"_L1, mechanism}, {"handled"_L1, false}}}};
    // An exception's own words may repeat what it was given: they are never read.
    if (!signal.isEmpty())
        value.insert("value"_L1, event.sent ? signal + u" sent by another process"_s : signal);
    if (const QJsonArray frames = stack(event.frames); !frames.isEmpty())
        value.insert("stacktrace"_L1, QJsonObject{{"frames"_L1, frames}});
    return {{"values"_L1, QJsonArray{value}}};
}

[[nodiscard]] QJsonObject contexts(const Reports::System &system) {
    QJsonObject os;
    put(os, "name"_L1, plain(system.os));
    put(os, "version"_L1, plain(system.osVersion));
    put(os, "kernel_version"_L1, as(u"[0-9]{1,4}(?:\\.[0-9]{1,6}){0,3}"_s, system.kernel));
    QJsonObject qt{{"name"_L1, "Qt"_L1}};
    put(qt, "version"_L1, plain(system.qt));
    QJsonObject device;
    put(device, "arch"_L1, plain(system.arch));
    return {{"os"_L1, os}, {"runtime"_L1, qt}, {"device"_L1, device}};
}

} // namespace

Reports::System Reports::thisSystem(const Build &build, const QString &program) {
    // The numbers of the kernel's version alone: a kernel built here may name who built it.
    static const QRegularExpression numbers(u"\\A[0-9]+(?:\\.[0-9]+){0,3}"_s);
    return {.release = build.release,
            .environment = build.environment,
            .program = program,
            .os = QSysInfo::productType(),
            .osVersion = QSysInfo::productVersion(),
            .kernel = numbers.match(QSysInfo::kernelVersion()).captured(),
            .arch = QSysInfo::currentCpuArchitecture(),
            .qt = QString::fromLatin1(qVersion())};
}

QString Reports::newEventId() { return QUuid::createUuid().toString(QUuid::Id128); }

QString Reports::reportCategory(const QString &category) {
    static const QStringList parts{u"app"_s, u"ai"_s, u"library"_s, u"graph"_s, u"plugins"_s, u"sites"_s, u"sync"_s, u"hub"_s, u"qml"_s};
    return parts.contains(category) ? category : QString();
}

QJsonObject Reports::toJson(const Event &event, const ReportScrub::Place &place) {
    const QString category = reportCategory(event.category);
    const QString plugin = ReportScrub::plugin(event.plugin, place);
    QJsonObject tags;
    put(tags, "program"_L1, oneOf({u"window"_s, u"cli"_s, u"mcp"_s}, event.system.program, u"cli"_s));
    put(tags, "category"_L1, category);
    put(tags, "plugin"_L1, plugin);
    QJsonObject json{{"event_id"_L1, as(u"[0-9a-f]{32}"_s, event.id)},
                     {"timestamp"_L1, stamp(event.when)},
                     {"platform"_L1, "native"_L1},
                     {"level"_L1, level(event.level)},
                     {"release"_L1, releaseOf(event.system.release)},
                     {"environment"_L1, environmentOf(event.system.environment)},
                     {"tags"_L1, tags},
                     {"contexts"_L1, contexts(event.system)}};
    put(json, "logger"_L1, category);
    const QString message = category == "plugins"_L1 ? QString() : ReportScrub::text(event.message, place);
    if (!message.isEmpty())
        json.insert("logentry"_L1, QJsonObject{{"formatted"_L1, message}});
    if (const QJsonObject thrown = exception(event); !thrown.isEmpty())
        json.insert("exception"_L1, thrown);
    else if (const QJsonArray frames = stack(event.frames); !frames.isEmpty())
        json.insert("stacktrace"_L1, QJsonObject{{"frames"_L1, frames}});
    if (const QJsonArray loaded = images(event.images); !loaded.isEmpty())
        json.insert("debug_meta"_L1, QJsonObject{{"images"_L1, loaded}});
    if (const QJsonArray before = crumbs(event.crumbs, place); !before.isEmpty())
        json.insert("breadcrumbs"_L1, QJsonObject{{"values"_L1, before}});
    return json;
}

QByteArray Reports::envelope(QJsonObject event, const QString &installId, const QDateTime &sentAt) {
    const QString id = as(u"[0-9a-f]{32}"_s, installId);
    // Sentry looks up where a sender is by their address, whatever ip_address
    // and infer_ip say, unless the event has a place already (#325): this one
    // names none. The project removes the field besides (docs/release.md).
    QJsonObject user{{"ip_address"_L1, QJsonValue::Null}, {"geo"_L1, QJsonObject{{"region"_L1, "withheld"_L1}}}};
    put(user, "id"_L1, id);
    event.insert("user"_L1, user);
    event.insert("sdk"_L1, QJsonObject{{"name"_L1, "omabook.reports"_L1},
                                       {"version"_L1, OMABOOK_VERSION ""_L1},
                                       {"settings"_L1, QJsonObject{{"infer_ip"_L1, "never"_L1}}}});
    const QByteArray body = QJsonDocument(event).toJson(QJsonDocument::Compact);
    const QJsonObject header{{"event_id"_L1, event.value("event_id"_L1)}, {"sent_at"_L1, stamp(sentAt)}};
    const QJsonObject item{{"type"_L1, "event"_L1}, {"content_type"_L1, "application/json"_L1}, {"length"_L1, body.size()}};
    return QJsonDocument(header).toJson(QJsonDocument::Compact) + '\n' + QJsonDocument(item).toJson(QJsonDocument::Compact) + '\n' + body
           + '\n';
}

QByteArray Reports::sessionEnvelope(const Run &run, const QDateTime &sentAt) {
    static constexpr std::array statuses{"ok"_L1, "exited"_L1, "crashed"_L1};
    QJsonObject update{
        {"sid"_L1, as(u"[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}"_s, run.id)},
        {"started"_L1, stamp(run.started)},
        {"status"_L1, statuses.at(static_cast<std::size_t>(run.status))},
        {"errors"_L1, run.errors},
        {"attrs"_L1, QJsonObject{{"release"_L1, releaseOf(run.release)}, {"environment"_L1, environmentOf(run.environment)}}}};
    put(update, "did"_L1, as(u"[0-9a-f]{32}"_s, run.installId));
    // The first update of a run says so; a run still going has no duration yet.
    if (!run.announced)
        update.insert("init"_L1, true);
    if (run.status != Run::Status::Ok)
        update.insert("duration"_L1, static_cast<double>(run.milliseconds) / 1000);
    const QByteArray body = QJsonDocument(update).toJson(QJsonDocument::Compact);
    const QJsonObject header{{"sent_at"_L1, stamp(sentAt)}};
    const QJsonObject item{{"type"_L1, "session"_L1}, {"length"_L1, body.size()}};
    return QJsonDocument(header).toJson(QJsonDocument::Compact) + '\n' + QJsonDocument(item).toJson(QJsonDocument::Compact) + '\n' + body
           + '\n';
}

QString Reports::debugId(const QString &buildId) {
    // The first 16 bytes read as a GUID, whose first three parts are written
    // with their bytes the other way round.
    const QByteArray bytes = QByteArray::fromHex(buildId.toLatin1()).leftJustified(16, '\0', true);
    if (buildId.isEmpty())
        return {};
    const std::array<int, 16> order{3, 2, 1, 0, 5, 4, 7, 6, 8, 9, 10, 11, 12, 13, 14, 15};
    QByteArray swapped;
    for (const int at : order)
        swapped.append(bytes.at(at));
    return QUuid::fromRfc4122(swapped).toString(QUuid::WithoutBraces);
}
