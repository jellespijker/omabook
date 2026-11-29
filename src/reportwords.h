#pragma once

#include <QString>

// The words a report may say (#17): the technical English Omabook, Qt and the
// system say what went wrong in, and the names of the programs and formats it
// works with. A word that isn't here is left out of a report. Add one only if
// no book, person or place is likely to be named by it where it stands alone.
namespace ReportWords {

// Whether `word` may be said: in small letters, or capitalised as a message's
// `first` word, or exactly one of the names that are written with capitals.
[[nodiscard]] bool known(const QString &word, bool first);

} // namespace ReportWords
