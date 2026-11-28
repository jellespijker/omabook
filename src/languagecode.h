#pragma once

#include <QString>

// A book's language as its code (#237): Calibre and some files write three
// letters ("eng", "ger"), most files two ("en", "de"), and one language is to
// be found under one of them.
namespace LanguageCode {

// The two-letter code (ISO 639-1) of a code of three letters that has one,
// with what followed it ("eng-GB" is "en-GB"); anything else as written.
[[nodiscard]] QString twoLetter(const QString &written);

} // namespace LanguageCode
