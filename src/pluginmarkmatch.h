#pragma once

#include <QList>
#include <QStringView>
#include <span>

#include "pluginmarks.h"

// Finding the words a plugin marks (PluginMarks, #313) in a section's text:
// the book's own, as a plugin reads it, or the chapter as the page shows it.
//
// - Soft hyphens and other characters that take no room don't count, and a
//   run of white space of any kind (a no-break space, the end of a line) is
//   one space; capitals count.
// - Words are found whole: "5 feet" is not in "25 feet", nor in "5.5 feet",
//   and "1" is not the start of "1,000". Words that start or end with a sign
//   ("$5", "40 %") are bounded by it.
// - `before` and `after` keep the places whose neighbouring words are those:
//   the words (runs of letters and digits) just before and after, whatever
//   punctuation stands between. One without a word in it (a sign) has to
//   stand there as it is.
namespace PluginMarkMatch {

// Where the mark of that index is in the text: from `start`, `length` characters of it.
struct Found {
    qsizetype start = 0, length = 0, mark = 0;
    bool operator==(const Found &) const = default;
};

// Every place of every mark, in the order of the text, then of the marks.
// Places of different marks may overlap.
[[nodiscard]] QList<Found> find(QStringView text, std::span<const PluginMarks::Mark> marks);

} // namespace PluginMarkMatch
