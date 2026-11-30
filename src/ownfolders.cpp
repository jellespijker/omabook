#include "ownfolders.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <algorithm>
#include <deque>
#include <filesystem>
#include <optional>
#include <ranges>
#include <system_error>
#include <vector>

using namespace Qt::StringLiterals;
using std::filesystem::path;

namespace {

// The most links followed in one path, as the system gives up.
constexpr int mostLinks = 40;
// How far below the config folder the person's own links are looked for:
// mods/<mod>/<file>.
constexpr int linksBelow = 3;

// Where `path` leads: every link followed where it stands, so that ".." after
// one goes up from where it leads. Nothing for a loop of links.
[[nodiscard]] std::optional<path> followed(const path &given) {
    std::error_code failed;
    const path whole = std::filesystem::absolute(given, failed);
    if (failed)
        return std::nullopt;
    std::deque<path> left(whole.begin(), whole.end());
    path at;
    for (int links = 0; !left.empty();) {
        const path part = std::move(left.front());
        left.pop_front();
        if (part.empty() || part == ".")
            continue;
        if (part == "..") {
            at = at.parent_path();
            continue;
        }
        const path next = at / part; // a root replaces what was there
        if (!std::filesystem::is_symlink(std::filesystem::symlink_status(next, failed))) {
            at = next;
            continue;
        }
        const path target = std::filesystem::read_symlink(next, failed);
        if (failed || ++links > mostLinks)
            return std::nullopt;
        if (target.is_absolute())
            at.clear();
        left.insert(left.begin(), target.begin(), target.end());
    }
    return at;
}

[[nodiscard]] path native(const QString &name) { return {QFile::encodeName(name).toStdString()}; }

// Adds where the links in `folder` lead, and those in the folders there.
void addLinked(const path &folder, int below, std::vector<path> &held) {
    std::error_code failed;
    for (std::filesystem::directory_iterator entry(folder, std::filesystem::directory_options::skip_permission_denied, failed), end;
         !failed && entry != end; entry.increment(failed)) {
        std::error_code unknown;
        if (entry->is_symlink(unknown)) {
            if (const auto target = followed(entry->path()))
                held.push_back(*target);
        }
        if (below > 1 && entry->is_directory(unknown))
            addLinked(entry->path(), below - 1, held);
    }
}

[[nodiscard]] std::vector<path> ownFolders() {
    using Paths = QStandardPaths;
    const QString state = qEnvironmentVariable("XDG_STATE_HOME", QDir::homePath() + u"/.local/state"_s);
    const QString config = Paths::writableLocation(Paths::GenericConfigLocation) + u"/omabook"_s;
    std::vector<path> held;
    for (const QString &folder : {config, Paths::writableLocation(Paths::GenericDataLocation) + u"/omabook"_s,
                                  Paths::writableLocation(Paths::GenericCacheLocation) + u"/omabook"_s, state + u"/omabook"_s})
        if (const auto where = followed(native(folder)))
            held.push_back(*where);
    addLinked(native(config), linksBelow, held);
    return held;
}

// Whether `path`, followed, is `folder` or below it. The same folder by
// another name (a file system that doesn't tell cases apart) counts.
[[nodiscard]] bool within(path where, const path &folder) {
    while (true) {
        std::error_code missing;
        if (where == folder || std::filesystem::equivalent(where, folder, missing))
            return true;
        if (where == where.parent_path())
            return false;
        where = where.parent_path();
    }
}

} // namespace

bool OwnFolders::holds(const QString &place) {
    const auto where = followed(native(place));
    return !where || std::ranges::any_of(ownFolders(), [&](const path &folder) { return within(*where, folder); });
}
