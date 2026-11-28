#pragma once

#include <QString>

// How words are compared when a book is looked for (#236): without their case
// and, in Latin and Greek, without their accents, so "uber" finds "Über", as
// the search inside books does. Marks of other scripts say which letter it is
// (a kana's voicing, a vowel sign) and stay.
namespace SearchFold {

[[nodiscard]] QString folded(const QString &text);

// Whether `text` holds `word`, both folded.
[[nodiscard]] bool contains(const QString &text, const QString &word);

} // namespace SearchFold
