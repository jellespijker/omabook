#pragma once

#include <QJSValue>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <memory>

struct Book;
class Document;
class Library;
class QJSEngine;
class ScriptPlugin;

// A book as a plugin is told of it (#137): what `omabook list --json` gives,
// (`generated` and `identifiers` always, #128) with `has_cover`, and `global_id`,
// the book's id that is the same on every computer (ADR 0001), where its
// number here is not; with `files` and `cover` too when `whole`.
namespace ScriptBook {
[[nodiscard]] QJsonObject of(const Library *library, const Book &book, bool whole = false);
} // namespace ScriptBook

// The C++ side of what a plugin writes beside a book being read (#137),
// built in scriptreading.js, which the script sees and this never is:
// `omabook.reader.selection()`, the words the reader has selected as a
// passage; `omabook.passages`, which makes a passage at a place of a book and
// finds one again in the book's text as it is now (Passage, ADR 0004); and of
// `omabook.marks`, the words it marks in a book (#313); and of
// `omabook.library`, a book by its global id, the shared or published
// spaces it is in (BookSpaces), and how a book or an author writes (#176).
class ScriptReading : public QObject {
    Q_OBJECT

public:
    explicit ScriptReading(ScriptPlugin *plugin) : m_plugin(plugin) {}

    // What scriptreading.js makes of this: {reader, passages, marks, library}, for scriptprelude.js.
    [[nodiscard]] QJSValue build(QJSEngine &engine);

    // Each answers JSON, which the wrapper parses.
    Q_INVOKABLE QString selection() const;
    // `given` is a place {section, fraction}, with the words chosen there
    // (`quote`) or not, a passage, or a selection ({book, passage}).
    Q_INVOKABLE QString make(double book, const QString &given);
    Q_INVOKABLE QString find(double book, const QString &passage);
    Q_INVOKABLE QString byGlobalId(const QString &id);
    Q_INVOKABLE QString sharedIn(double book);
    // omabook.marks (#313): the words this plugin marks in a section of a book
    // (PluginMarks), given and answered as JSON; set answers how many were
    // kept, and clear takes a book's away, or with 0 every book's.
    Q_INVOKABLE int setMarks(double book, int section, const QString &marks);
    Q_INVOKABLE QString listMarks(double book, int section);
    Q_INVOKABLE void clearMarks(double book);
    // A book's style profile and an author's (StyleProfile, #176), as far as
    // each was read; `tenant` names the author's books' tenant, or is empty.
    Q_INVOKABLE QString style(double book);
    Q_INVOKABLE QString authorStyle(const QString &author, const QString &tenant);

private:
    [[nodiscard]] Library *library() const;
    void fail(const QString &why);
    // A section of a book there is, to mark: the book as it is read, or none,
    // having thrown.
    [[nodiscard]] std::unique_ptr<Document> markable(double book, int section);

    ScriptPlugin *m_plugin;
};
