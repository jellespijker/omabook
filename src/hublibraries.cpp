#include "hublibraries.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <QStringList>
#include <span>

#include "hubkeeper.h"
#include "hubrequests.h"
#include "library.h"
#include "log.h"

using namespace Qt::StringLiterals;
using Code = Failure::Code;

namespace {

// How many of the changes the status tells of.
constexpr qsizetype told = 5;
constexpr qsizetype longestName = 64;

// Whether `asked` holds only `fields` (and what every request holds).
[[nodiscard]] std::expected<void, Failure> onlyThese(const QJsonObject &asked, const QStringList &fields) {
    for (const QString &field : asked.keys())
        if (field != "request"_L1 && field != "computer"_L1 && !fields.contains(field))
            return std::unexpected(Failure(Code::HubSetField, {u"?"_s}));
    return {};
}

[[nodiscard]] QString computerOf(const QJsonObject &asked) { return asked.value("computer"_L1).toString(u"this hub"_s); }

} // namespace

HubLibraries::HubLibraries(HubKeeper &keeper, const QString &state)
    : m_keeper(keeper), m_changes(QDir(state).filePath(u"library-changes.json"_s)) {}

bool HubLibraries::isName(const QString &name) {
    static const QRegularExpression named(u"^[\\p{L}\\p{N}_-][\\p{L}\\p{N} _-]*$"_s);
    return name.size() <= longestName && named.match(name).hasMatch() && !name.endsWith(u' ');
}

std::expected<QJsonObject, Failure> HubLibraries::status() const {
    QJsonArray kept;
    const auto counted = m_keeper.get().whole([&kept](std::span<Library *const> libraries) -> std::expected<void, Failure> {
        for (const Library *library : libraries)
            kept.append(QJsonObject{{"name", QFileInfo(library->root()).fileName()}, {"books", library->books().size()}});
        return {};
    });
    if (!counted)
        return std::unexpected(counted.error());
    return QJsonObject{
        {"libraries", kept}, {"aside", QJsonArray::fromStringList(m_keeper.get().aside())}, {"changes", m_changes.latest(told)}};
}

std::expected<QJsonObject, Failure> HubLibraries::make(const QJsonObject &asked) {
    if (const auto only = onlyThese(asked, {u"name"_s}); !only)
        return std::unexpected(only.error());
    const QString name = asked.value("name"_L1).toString();
    if (!isName(name))
        return std::unexpected(Failure(Code::HubLibraryName, {name.left(longestName)}));
    if (m_keeper.get().names().contains(name) || m_keeper.get().aside().contains(name))
        return std::unexpected(Failure(Code::HubLibraryExists, {name}));
    if (const auto recorded = m_changes.record(computerOf(asked), {{"made", name}}); !recorded)
        return std::unexpected(recorded.error());
    if (const auto made = m_keeper.get().make(name); !made)
        return std::unexpected(made.error());
    qCInfo(lcHub).noquote() << computerOf(asked) << "made the library" << name << "on the hub.";
    return status();
}

std::expected<QJsonObject, Failure> HubLibraries::keep(const QJsonObject &asked) {
    if (const auto only = onlyThese(asked, {u"name"_s, u"keep"_s}); !only)
        return std::unexpected(only.error());
    if (!asked.value("keep"_L1).isBool())
        return std::unexpected(Failure(Code::HubSetField, {u"keep"_s}));
    const QString name = asked.value("name"_L1).toString();
    const bool keeping = asked.value("keep"_L1).toBool();
    if (!keeping && !m_keeper.get().names().contains(name))
        return std::unexpected(Failure(Code::HubNoSuchLibrary, {name.left(longestName)}));
    if (keeping && !m_keeper.get().aside().contains(name))
        return std::unexpected(Failure(Code::HubLibraryNotAside, {name.left(longestName)}));
    if (const auto recorded = m_changes.record(computerOf(asked), {{keeping ? "kept" : "set_aside", name}}); !recorded)
        return std::unexpected(recorded.error());
    if (const auto done = keeping ? m_keeper.get().keepAgain(name) : m_keeper.get().setAside(name); !done)
        return std::unexpected(done.error());
    qCInfo(lcHub).noquote() << computerOf(asked) << (keeping ? "had the hub keep the library" : "set the library") << name
                            << (keeping ? "again." : "aside.");
    return status();
}

void HubLibraries::addTo(HubRequests &requests) {
    requests.add(u"libraries"_s, [this](const QJsonObject &, HubKeeper &) { return status(); });
    requests.add(u"library-make"_s, [this](const QJsonObject &asked, HubKeeper &) { return make(asked); });
    requests.add(u"library-keep"_s, [this](const QJsonObject &asked, HubKeeper &) { return keep(asked); });
}
