#include "spots.h"

#include <QMap>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <utility>

#include "changelog.h"
#include "changelogfields.h"
#include "library.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

// What a spot is in the change log, and the fields said of one.
constexpr auto entity = "spot"_L1;
constexpr auto nameField = "name"_L1;
constexpr auto parentField = "parent"_L1;

// A name as two are compared: without the blanks around it, and without regard to case.
[[nodiscard]] QString keyOf(const QString &name) { return name.simplified().toCaseFolded(); }

[[nodiscard]] QStringList keysOf(const QStringList &names) {
    QStringList keys;
    for (const QString &name : names)
        keys << keyOf(name);
    return keys;
}

// Whether `path` ends with `end`, name by name.
[[nodiscard]] bool endsWith(const QStringList &path, const QStringList &end) {
    return end.size() <= path.size() && path.sliced(path.size() - end.size()) == end;
}

[[nodiscard]] std::unexpected<Failure> failed(Failure::Code code, const QStringList &arguments = {}) {
    return std::unexpected(Failure(code, arguments));
}

void say(const Library &library, const QString &id, QLatin1StringView field, const QString &value) {
    ChangeLog::append(library, {Spaces::personalSpace(library), QString(entity), id, QString(field), value, std::nullopt});
}

} // namespace

QJsonObject Spot::toJson() const { return {{"id", id}, {"name", name}, {"parent", parent}}; }

SpotTree::SpotTree(const Library &library) {
    const QMap<QString, ChangeLogFields::Map> logged = ChangeLogFields::latestOf(library, QString(entity));
    for (auto said = logged.cbegin(); said != logged.cend(); ++said)
        m_spots.insert(
            said.key(),
            {.spot = {.id = said.key(), .name = said->value(QString(nameField)).value, .parent = said->value(QString(parentField)).value},
             .removed = ChangeLogFields::saysRemoved(*said)});
}

QList<Spot> SpotTree::all() const {
    QList<std::pair<QStringList, Spot>> paths;
    for (const Known &known : m_spots)
        if (!known.removed)
            paths.append({keysOf(path(known.spot.id)), known.spot});
    std::ranges::sort(paths, {}, &std::pair<QStringList, Spot>::first);
    QList<Spot> spots;
    for (const auto &[keys, spot] : std::as_const(paths))
        spots << spot;
    return spots;
}

QString SpotTree::standing(const QString &id) const {
    // A tree two computers each changed while apart can say a spot is under one under it: each is passed once.
    QSet<QString> passed;
    for (QString at = id; !at.isEmpty() && !passed.contains(at);) {
        const auto known = m_spots.constFind(at);
        if (known == m_spots.cend())
            return {};
        if (!known->removed)
            return at;
        passed.insert(at);
        at = known->spot.parent;
    }
    return {};
}

std::optional<Spot> SpotTree::spot(const QString &id) const {
    const QString at = standing(id);
    return at.isEmpty() ? std::nullopt : std::optional(m_spots.value(at).spot);
}

QStringList SpotTree::path(const QString &id) const {
    QStringList names;
    QSet<QString> passed;
    for (QString at = standing(id); !at.isEmpty() && !passed.contains(at); at = standing(m_spots.value(at).spot.parent)) {
        passed.insert(at);
        names.prepend(m_spots.value(at).spot.name);
    }
    return names;
}

QString SpotTree::pathText(const QString &id) const { return path(id).join(Spots::separator()); }

QList<Spot> SpotTree::in(const QString &parent) const {
    QList<Spot> spots;
    for (const Spot &spot : all())
        if (standing(spot.parent) == parent)
            spots << spot;
    return spots;
}

std::expected<Spot, Failure> SpotTree::find(const QString &said) const {
    const QString word = said.trimmed();
    if (const auto known = m_spots.constFind(word); known != m_spots.cend() && !known->removed)
        return known->spot;
    const QStringList asked = keysOf(Spots::parts(word));
    // Those whose whole path it is, those whose path it ends, and those whose id it starts.
    QList<Spot> whole;
    QList<Spot> ending;
    QList<Spot> starting;
    for (const Spot &spot : all()) {
        const QStringList keys = keysOf(path(spot.id));
        if (!asked.isEmpty() && keys == asked)
            whole << spot;
        else if (!asked.isEmpty() && endsWith(keys, asked))
            ending << spot;
        if (!word.isEmpty() && (spot.id.startsWith(word) || spot.id.mid(3).startsWith(word)))
            starting << spot;
    }
    for (const QList<Spot> &found : {whole, ending, starting}) {
        if (found.size() == 1)
            return found.first();
        if (found.size() > 1) {
            QStringList paths;
            for (const Spot &spot : found)
                paths << pathText(spot.id);
            return failed(Failure::Code::WhichSpot, {word, paths.join("; "_L1)});
        }
    }
    return failed(Failure::Code::NoSuchSpot, {word});
}

QString Spots::separator() { return u" › "_s; }

QStringList Spots::parts(const QString &path) {
    QStringList names;
    for (const QString &part : QString(path).replace(u'>', u'›').split(u'›'))
        if (const QString name = part.simplified(); !name.isEmpty())
            names << name;
    return names;
}

std::expected<Spot, Failure> Spots::add(const Library &library, const QString &path, const QString &in) {
    const QStringList names = parts(path);
    if (names.isEmpty())
        return failed(Failure::Code::SpotNeedsName);
    // At once: the spots there are read before one is written.
    const Library::Batch batch(library, Library::Batch::Lock::AtOnce);
    if (!batch.begun())
        return failed(Failure::Code::LibraryBusy);
    const SpotTree tree(library);
    if (!in.isEmpty() && tree.standing(in) != in)
        return failed(Failure::Code::NoSuchSpot, {in});
    std::optional<Spot> made;
    QString parent = in;
    for (const QString &name : names) {
        const QList<Spot> there = made ? QList<Spot>() : tree.in(parent);
        const auto same = std::ranges::find_if(there, [&name](const Spot &spot) { return keyOf(spot.name) == keyOf(name); });
        if (same != there.cend()) {
            parent = same->id;
            continue;
        }
        made = Spot{.id = u"sp:"_s + QUuid::createUuid().toString(QUuid::WithoutBraces), .name = name, .parent = parent};
        say(library, made->id, nameField, made->name);
        if (!parent.isEmpty())
            say(library, made->id, parentField, parent);
        parent = made->id;
    }
    if (!made)
        return failed(Failure::Code::SpotThere, {tree.pathText(parent)});
    return *made;
}
