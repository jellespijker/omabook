#pragma once

#include <QString>
#include <QStringList>
#include <optional>

// What is said, before anything is set up, of arguments that can't be meant;
// nothing when they can. `--library "$UNSET"` is a mistake, not the folder
// omabook runs in (#234). What isn't a command is the window's, whose one word
// is a book: a word that is neither is said to be that, before any window,
// rather than leaving the window to complain about an option a command would take.
[[nodiscard]] std::optional<QString> startRefusal(const QStringList &given, bool command);

// Whether there is such a refusal, which is then said on standard error.
[[nodiscard]] bool refusedStart(const QStringList &given, bool command);
