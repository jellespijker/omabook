#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QStringView>

// The words a plugin marks in a book, with a short text of its own on each
// (omabook.marks, #313): kept per plugin on this computer alone, beside the
// plugins in their folder's .marks/<plugin>/<book>/<section>.json, a file a
// section, so setting one never rewrites another. The book is named by its
// global id, so another library's book of the same number takes none of them.
// Nothing of them is in the library, travels in a sync or is shown to a model.
// A plugin that is removed takes its marks with it.
namespace PluginMarks {

// The most characters of a tooltip, and of a mark's words; the most of the
// neighbouring words on either side; and the most marks of one section.
inline constexpr qsizetype maxTooltip = 500;
inline constexpr qsizetype maxText = 500;
inline constexpr qsizetype maxNeighbours = 200;
inline constexpr qsizetype maxMarks = 2000;

// Words of a section to mark (as the book's text has them), the text shown on
// them, and the neighbouring words that pick where they are meant.
struct Mark {
    QString text, tooltip, before, after;
    bool operator==(const Mark &) const = default;
};

// The marks as they are kept: without those that have no words or no tooltip,
// and those said twice (the same words and neighbours: the first stays); a
// tooltip and the neighbours cut to their limits, the neighbours at the end
// away from the words; a mark of more words than the limit left out; and no
// more than maxMarks of them.
[[nodiscard]] QList<Mark> kept(const QList<Mark> &marks);

// One plugin's marks of one book, by its folder's name and the book's global
// id, in the folder the plugins are in.
struct Place {
    QString plugins, plugin, book;
};
// Replaces the marks of a section with these (as kept() left them); none
// takes the section's marks away. False when that couldn't be done.
[[nodiscard]] bool write(const Place &place, int section, const QList<Mark> &marks);
// The marks of a section, and of every section that has any.
[[nodiscard]] QList<Mark> read(const Place &place, int section);
[[nodiscard]] QMap<int, QList<Mark>> read(const Place &place);
// Takes away the marks of a book, and of every book of a plugin's.
[[nodiscard]] bool clear(const Place &place);
[[nodiscard]] bool forget(const QString &plugins, const QString &plugin);
// The plugins that have marks. Those of one whose folder is gone (removed by
// hand) are deleted on the way.
[[nodiscard]] QStringList marking(const QString &plugins);

} // namespace PluginMarks
