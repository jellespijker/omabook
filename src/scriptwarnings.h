#pragma once

#include <QList>
#include <QString>
#include <QStringView>

// What a plugin's script does that Qt's engine takes and then silently gets
// wrong (#317): lookbehind and \p{...} in a regular expression, which parse and
// never match, and named groups, which parse and leave match.groups undefined.
// Only regular expressions are looked at, a literal or the words given to
// RegExp; the same words in a comment or in any other string are nothing.
namespace ScriptWarnings {

struct Warning {
    QString file;
    int line = 0;
    QString message;
};

// Those of one script, whose name is `file`.
[[nodiscard]] QList<Warning> inScript(QStringView script, const QString &file);

// Those of every script (.js, .mjs) of a plugin's folder, in the order of
// their names; not what is under data/, which the plugin wrote.
[[nodiscard]] QList<Warning> inFolder(const QString &folder);

} // namespace ScriptWarnings
