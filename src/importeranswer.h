#pragma once

#include <QJsonValue>
#include <QString>

class Library;
class ScriptPlugin;

// What a script's importer (omabook.importer.register) answered for a book
// that just came in, put into the library: the details it gave laid over the
// book's own, and, from a plugin with the "books" permission, a new version
// of the book's file (#429). That file is one under the plugin's data/ folder,
// of a format the book came with; it is admitted as any file coming in is, and
// the one it replaces goes to the trash. This is the one way a plugin rewrites
// a book a person added, and only as the book comes in, as Calibre's file
// type plugins do.
namespace ImporterAnswer {

struct Outcome {
    bool details = false; // the book's details changed
    bool file = false;    // its file was put in place of the one that came in
    QString problem;      // English, for the plugin's error: why what it answered wasn't all taken
};

// What `answer` (nothing, or `{title, tags, ..., file}`) does to book `id`.
[[nodiscard]] Outcome apply(Library &library, qint64 id, const ScriptPlugin &plugin, const QJsonValue &answer);

} // namespace ImporterAnswer
