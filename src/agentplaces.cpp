#include "agentplaces.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <algorithm>
#include <filesystem>
#include <optional>
#include <ranges>
#include <system_error>
#include <vector>

#include "ownfolders.h"

using namespace Qt::StringLiterals;
using std::filesystem::path;

namespace {

[[nodiscard]] path native(const QString &name) { return {QFile::encodeName(name).toStdString()}; }

[[nodiscard]] QString allowed() {
    return u"A tool writes only a new file, or into a folder, in the person's home folder or the temporary folder (%1): "
           "never over a file that is there, never a hidden file or folder (a name that starts with a dot) or where one "
           "leads, and never Omabook's own folders. Choose another place, or ask the person to do it themselves."_s.arg(QDir::tempPath());
}

[[nodiscard]] std::unexpected<QString> refused(const QString &argument, const QString &place, const QString &why) {
    return std::unexpected(u"\"%1\" is refused: %2 %3. %4"_s.arg(argument, place, why, allowed()));
}

// The home and the temporary folder, as they are named and where that leads;
// neither when it is the whole file system.
[[nodiscard]] std::vector<path> roots() {
    std::vector<path> found;
    for (const QString &folder : {QDir::homePath(), QDir::tempPath()}) {
        const path named = native(folder).lexically_normal();
        for (const path &one : {named, OwnFolders::followed(named).value_or(named)})
            if (one != one.root_path())
                found.push_back(one);
    }
    return found;
}

// The names from `folder` down to `where`; nothing when it is not in there.
[[nodiscard]] std::optional<std::vector<path>> below(path where, const path &folder) {
    std::vector<path> names;
    while (true) {
        std::error_code missing;
        if (where == folder || std::filesystem::equivalent(where, folder, missing))
            return names;
        if (where == where.parent_path())
            return std::nullopt;
        names.push_back(where.filename());
        where = where.parent_path();
    }
}

// The names below the nearest of the roots `where` is in.
[[nodiscard]] std::optional<std::vector<path>> atRoot(const path &where) {
    std::optional<std::vector<path>> nearest;
    for (const path &root : roots())
        if (auto names = below(where, root); names && (!nearest || names->size() < nearest->size()))
            nearest = std::move(names);
    return nearest;
}

[[nodiscard]] bool hidden(const path &name) {
    const std::string &text = name.native();
    return text.starts_with('.') && text != "." && text != "..";
}

// Where the hidden places that run what is in them lead, when the person has
// linked them elsewhere: every hidden link in the home folder, every link in
// the config folder, and the folders of autostart entries, units, programs and
// launchers. Not one that leads to the home or the temporary folder, or above.
[[nodiscard]] std::vector<path> linkedAway() {
    using Paths = QStandardPaths;
    const QString home = QDir::homePath();
    const QString config = Paths::writableLocation(Paths::GenericConfigLocation);
    const QString data = Paths::writableLocation(Paths::GenericDataLocation);
    std::vector<path> places;
    for (const QString &folder : {config, config + u"/autostart"_s, config + u"/systemd"_s, config + u"/systemd/user"_s,
                                  config + u"/environment.d"_s, data + u"/systemd"_s, data + u"/systemd/user"_s, data + u"/applications"_s,
                                  data + u"/dbus-1"_s, home + u"/.local"_s, home + u"/.local/bin"_s})
        places.push_back(native(folder));
    for (const auto &[folder, everyLink] : {std::pair{home, false}, std::pair{config, true}}) {
        std::error_code failed;
        for (std::filesystem::directory_iterator entry(native(folder), std::filesystem::directory_options::skip_permission_denied, failed),
             end;
             !failed && entry != end; entry.increment(failed)) {
            std::error_code unknown;
            if ((everyLink || hidden(entry->path().filename())) && entry->is_symlink(unknown))
                places.push_back(entry->path());
        }
    }
    const std::vector<path> whole = roots();
    std::vector<path> led;
    for (const path &place : places)
        if (const auto target = OwnFolders::followed(place);
            target && std::ranges::none_of(whole, [&](const path &root) { return OwnFolders::within(root, *target); }))
            led.push_back(*target);
    return led;
}

// Why `where`, one way the path can be read, is not for an agent to write.
[[nodiscard]] std::optional<QString> whyNot(const path &where, const std::vector<path> &led) {
    const auto names = atRoot(where);
    if (!names)
        return u"is outside the home folder and the temporary folder"_s;
    if (std::ranges::any_of(*names, hidden))
        return u"is, or is in, a hidden file or folder"_s;
    if (std::ranges::any_of(led, [&](const path &folder) { return OwnFolders::within(where, folder); }))
        return u"is where a hidden file or folder leads"_s;
    return std::nullopt;
}

// Whether something other than a folder is there: a file, or a link to one or
// to nothing.
[[nodiscard]] bool taken(const path &where) {
    std::error_code failed;
    return std::filesystem::exists(std::filesystem::symlink_status(where, failed)) && !std::filesystem::is_directory(where, failed);
}

} // namespace

std::expected<void, QString> AgentPlaces::admit(const QString &argument, const QString &place) {
    if (OwnFolders::holds(place))
        return std::unexpected(u"\"%1\" is in Omabook's own folders (its settings, plugins, views and data), which no tool "
                               "writes to, since what lies there can run without being approved: %2. %3"_s.arg(argument, place, allowed()));
    std::error_code failed;
    const path whole = std::filesystem::absolute(native(place), failed);
    // As written, with ".." taken off the name before it: what some tools do.
    const path tidied = whole.lexically_normal();
    const auto asTheSystem = OwnFolders::followed(whole);
    const auto asTidied = OwnFolders::followed(tidied);
    if (failed || !asTheSystem || !asTidied)
        return refused(argument, place, u"can't be followed"_s);
    const std::vector<path> led = linkedAway();
    for (const path &reading : {*asTheSystem, *asTidied})
        if (const auto why = whyNot(reading, led))
            return refused(argument, place, *why);
    // A hidden name on the way counts, wherever a link at it leads.
    const auto named = atRoot(tidied);
    if (std::ranges::any_of(named ? *named : std::vector<path>(tidied.begin(), tidied.end()), hidden))
        return refused(argument, place, u"is, or is in, a hidden file or folder"_s);
    if (taken(whole) || taken(tidied) || taken(*asTheSystem))
        return refused(argument, place, u"is already a file"_s);
    return {};
}

std::expected<void, QString> AgentPlaces::admitThere(const QString &argument, const QString &folder) {
    const QStringList names = folder.split(u'/', Qt::SkipEmptyParts);
    const bool fromHome = !folder.startsWith(u'/') && !folder.startsWith(u'~');
    const bool temporary = folder.startsWith("/tmp/"_L1);
    if ((fromHome || temporary) && std::ranges::none_of(names, [](const QString &name) { return name.startsWith(u'.'); }))
        return {};
    return std::unexpected(
        u"\"%1\" is refused: a tool starts a library on another computer only in a folder named from the "
        "home folder there (such as computer:Books/New) or under /tmp, with no hidden name (one that starts "
        "with a dot) or \"..\" in it, not %2. Choose another folder, or ask the person to do it themselves."_s.arg(argument, folder));
}
