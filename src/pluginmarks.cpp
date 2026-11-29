#include "pluginmarks.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <algorithm>

#include "jsonfile.h"
#include "log.h"

using namespace Qt::StringLiterals;

namespace PluginMarks {

namespace {

[[nodiscard]] QString folderOf(const QString &plugins) { return plugins + u"/.marks"_s; }

// The global id is hashed: it is a name from the library, not one for a folder.
[[nodiscard]] QString folderOf(const Place &place) {
    const QByteArray book = QCryptographicHash::hash(place.book.toUtf8(), QCryptographicHash::Sha256).toHex().left(32);
    return folderOf(place.plugins) + u'/' + place.plugin + u'/' + QString::fromLatin1(book);
}

// A plugin's name as a folder's, and a book that is named: nothing else leads to a file.
[[nodiscard]] bool named(const QString &plugin) { return !plugin.isEmpty() && !plugin.startsWith(u'.') && !plugin.contains(u'/'); }
[[nodiscard]] bool usable(const Place &place) { return !place.plugins.isEmpty() && named(place.plugin) && !place.book.isEmpty(); }

[[nodiscard]] QString fileOf(const Place &place, int section) { return folderOf(place) + u'/' + QString::number(section) + u".json"_s; }

// The first and the last `most` characters, never half of a pair.
[[nodiscard]] QString head(const QString &text, qsizetype most) {
    if (text.size() <= most)
        return text;
    return text.left(text.at(most - 1).isHighSurrogate() ? most - 1 : most);
}
[[nodiscard]] QString tail(const QString &text, qsizetype most) {
    if (text.size() <= most)
        return text;
    return text.right(text.at(text.size() - most).isLowSurrogate() ? most - 1 : most);
}

} // namespace

QList<Mark> kept(const QList<Mark> &marks) {
    QList<Mark> result;
    QSet<QStringList> said;
    for (const Mark &mark : marks) {
        if (result.size() >= maxMarks)
            break;
        if (mark.text.trimmed().isEmpty() || mark.text.size() > maxText || mark.tooltip.trimmed().isEmpty())
            continue;
        const Mark cut{mark.text, head(mark.tooltip, maxTooltip), tail(mark.before, maxNeighbours), head(mark.after, maxNeighbours)};
        const QStringList key{cut.text, cut.before, cut.after};
        if (said.contains(key))
            continue;
        said.insert(key);
        result.append(cut);
    }
    return result;
}

bool write(const Place &place, int section, const QList<Mark> &marks) {
    if (!usable(place) || section < 0)
        return false;
    const QString path = fileOf(place, section);
    if (marks.isEmpty())
        return !QFile::exists(path) || QFile::remove(path);
    QJsonArray list;
    for (const Mark &mark : marks)
        list << QJsonObject{{"text", mark.text}, {"tooltip", mark.tooltip}, {"before", mark.before}, {"after", mark.after}};
    const auto written = JsonFile::write(path, {{"marks", list}});
    if (!written)
        qCWarning(lcPlugins).noquote() << place.plugin + ": " + written.error().text();
    return written.has_value();
}

QList<Mark> read(const Place &place, int section) {
    if (!usable(place))
        return {};
    // A file that can't be read has been said in the log; it marks nothing.
    const QJsonArray list = JsonFile::object(fileOf(place, section)).value_or(QJsonObject()).value("marks"_L1).toArray();
    QList<Mark> marks;
    for (const auto &value : list) {
        const QJsonObject mark = value.toObject();
        marks.append({mark.value("text"_L1).toString(), mark.value("tooltip"_L1).toString(), mark.value("before"_L1).toString(),
                      mark.value("after"_L1).toString()});
    }
    // Edited by hand or not, never past the limits.
    return kept(marks);
}

QMap<int, QList<Mark>> read(const Place &place) {
    QMap<int, QList<Mark>> sections;
    if (!usable(place))
        return sections;
    for (const QString &name : QDir(folderOf(place)).entryList({u"*.json"_s}, QDir::Files)) {
        bool number = false;
        const int section = name.chopped(5).toInt(&number);
        if (!number)
            continue;
        if (const QList<Mark> marks = read(place, section); !marks.isEmpty())
            sections.insert(section, marks);
    }
    return sections;
}

bool clear(const Place &place) { return usable(place) && QDir(folderOf(place)).removeRecursively(); }

bool forget(const QString &plugins, const QString &plugin) {
    return !plugins.isEmpty() && named(plugin) && QDir(folderOf(plugins) + u'/' + plugin).removeRecursively();
}

QStringList marking(const QString &plugins) {
    QStringList found;
    for (const QString &plugin : QDir(folderOf(plugins)).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (QFileInfo::exists(plugins + u'/' + plugin))
            found << plugin;
        else if (!forget(plugins, plugin))
            qCWarning(lcPlugins).noquote() << plugin + ": what it marked in books can't be deleted";
    }
    return found;
}

} // namespace PluginMarks
