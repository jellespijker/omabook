#include "spots.h"

#include <QMap>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <utility>

#include "changelog.h"
#include "changelogfields.h"
#include "library.h"
#include "papercopies.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

// What a spot is in the change log, and the fields said of one.
constexpr auto entity = "spot"_L1;
constexpr auto nameField = "name"_L1;
constexpr auto parentField = "parent"_L1;
constexpr auto removedField = "removed"_L1;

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

// A change of the tree: the write begun at once and the tree read after, so
// that what a change is checked against cannot change under it.
struct Writing {
    explicit Writing(const Library &library) : batch(library, Library::Batch::Lock::AtOnce), tree(library) {}
    // Why not, when no write can be begun or there is no spot of that id.
    [[nodiscard]] std::expected<Spot, Failure> spot(const QString &id) const {
        if (!batch.begun())
            return failed(Failure::Code::LibraryBusy);
        // That spot itself, not the one above it where it was removed.
        const auto found = id.isEmpty() || tree.standing(id) != id ? std::nullopt : tree.spot(id);
        if (!found)
            return failed(Failure::Code::NoSuchSpot, {id});
        return *found;
    }
    // Refused when another spot in `parent` is called `name`.
    [[nodiscard]] std::expected<void, Failure> unclaimed(const QString &parent, const QString &name, const QString &id) const {
        for (const Spot &other : tree.in(parent))
            if (other.id != id && keyOf(other.name) == keyOf(name))
                return failed(Failure::Code::SpotThere, {tree.pathText(other.id)});
        return {};
    }

    Library::Batch batch;
    SpotTree tree;
};

// Each copy that stands in the spot `from` is put in `into` (empty: in no spot). How many were.
[[nodiscard]] std::expected<qsizetype, Failure> moveCopies(const Library &library, const SpotTree &tree, const QString &from,
                                                           const QString &into) {
    qsizetype moved = 0;
    for (PaperCopy copy : PaperCopies::all(library)) {
        if (copy.details.spot.isEmpty() || tree.standing(copy.details.spot) != from)
            continue;
        copy.details.spot = into;
        if (const auto changed = PaperCopies::change(library, copy.id, copy.details); !changed)
            return std::unexpected(changed.error());
        ++moved;
    }
    return moved;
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

QList<Spot> SpotTree::named(const QString &said) const {
    const QString word = said.trimmed();
    const QStringList asked = keysOf(Spots::parts(word));
    QList<Spot> found;
    for (const Spot &spot : all())
        if (spot.id == word || (!asked.isEmpty() && endsWith(keysOf(path(spot.id)), asked)))
            found << spot;
    return found;
}

bool SpotTree::within(const QString &id, const QString &above) const {
    const QString top = standing(above);
    QSet<QString> passed;
    for (QString at = standing(id); !top.isEmpty() && !at.isEmpty() && !passed.contains(at); at = standing(m_spots.value(at).spot.parent)) {
        if (at == top)
            return true;
        passed.insert(at);
    }
    return false;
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

std::expected<Spot, Failure> Spots::rename(const Library &library, const QString &id, const QString &name) {
    const QStringList names = parts(name);
    if (names.isEmpty())
        return failed(Failure::Code::SpotNeedsName);
    if (names.size() > 1)
        return failed(Failure::Code::SpotNameIsPath, {name.simplified()});
    const Writing writing(library);
    auto spot = writing.spot(id);
    if (!spot || spot->name == names.first())
        return spot;
    if (const auto clear = writing.unclaimed(writing.tree.standing(spot->parent), names.first(), id); !clear)
        return std::unexpected(clear.error());
    spot->name = names.first();
    say(library, id, nameField, spot->name);
    return spot;
}

std::expected<Spot, Failure> Spots::move(const Library &library, const QString &id, const QString &into) {
    const Writing writing(library);
    auto spot = writing.spot(id);
    if (!spot)
        return spot;
    const SpotTree &tree = writing.tree;
    if (!into.isEmpty() && tree.standing(into) != into)
        return failed(Failure::Code::NoSuchSpot, {into});
    // A spot in itself, or in one under it, would be a loop: no path from the top would reach it.
    if (!into.isEmpty() && tree.within(into, id))
        return failed(Failure::Code::SpotUnderItself, {tree.pathText(id), tree.pathText(into)});
    if (tree.standing(spot->parent) == into)
        return spot;
    if (const auto clear = writing.unclaimed(into, spot->name, id); !clear)
        return std::unexpected(clear.error());
    spot->parent = into;
    say(library, id, parentField, into);
    return spot;
}

std::expected<Spots::Removed, Failure> Spots::remove(const Library &library, const QString &id) {
    const Writing writing(library);
    const auto spot = writing.spot(id);
    if (!spot)
        return std::unexpected(spot.error());
    const SpotTree &tree = writing.tree;
    Removed removed{.spot = *spot, .path = tree.pathText(id), .into = tree.standing(spot->parent), .copies = 0, .spots = 0};
    // Where each stands now is written before the spot goes, so that the removal is the last word of it.
    for (const Spot &inside : tree.in(id)) {
        say(library, inside.id, parentField, removed.into);
        ++removed.spots;
    }
    const auto copies = moveCopies(library, tree, id, removed.into);
    if (!copies)
        return std::unexpected(copies.error());
    removed.copies = *copies;
    say(library, id, removedField, u"1"_s);
    return removed;
}
