#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QString>
#include <QThreadPool>
#include <expected>
#include <functional>
#include <utility>

#include "failure.h"
#include <memory>

class ScriptFiles;
class ScriptPlugin;

// The C++ side of `omabook.pdf`'s reading of PDFs (#304): a PDF's page sizes
// and a page drawn as a PNG, off the window's thread, and a library book's PDF
// copied into the plugin's data/ folder. scriptfiles.js makes the promises of
// it, which the script sees and this never is.
//
// A PDF is a file of the plugin's folder, by its path, or one the person
// picked, by its handle's number (`held`, 0 for none): reading either takes
// the `files` permission, as reading any file does.
class ScriptPdf : public QObject {
    Q_OBJECT

public:
    ScriptPdf(ScriptPlugin *plugin, ScriptFiles &files);
    ~ScriptPdf() override;
    ScriptPdf(const ScriptPdf &) = delete;
    ScriptPdf &operator=(const ScriptPdf &) = delete;
    ScriptPdf(ScriptPdf &&) = delete;
    ScriptPdf &operator=(ScriptPdf &&) = delete;

    // `answered` is given {pages: [{width, height}]} as JSON, in points.
    Q_INVOKABLE void info(const QString &path, int held, const QJSValue &answered, const QJSValue &refused);
    // `answered` is given the PNG of page `page` (from 0), `width` pixels
    // wide, or twice its width in points for 0 or less.
    Q_INVOKABLE void render(const QString &path, int held, int page, double width, const QJSValue &answered, const QJSValue &refused);
    // The PDF of library book `book` written as `path`, under data/: how many
    // bytes, or -1 with the script told why not.
    Q_INVOKABLE double copyBook(double book, const QString &path);

private:
    struct Open;
    struct Answer;
    // The file asked for, or why it can't be read.
    [[nodiscard]] std::expected<QString, Failure> asked(const QString &path, int held) const;
    // Runs `work` on this plugin's PDF thread, and gives its answer to the script.
    void read(const QString &path, int held, std::function<Answer(Open &, const QString &file)> work, const QJSValue &answered,
              const QJSValue &refused);
    void tell(int number, const Answer &answer);

    ScriptPlugin *m_plugin;
    ScriptFiles &m_files;
    // What to call with each answer under way, by its number: held here, so
    // the script's values are only ever touched on its own thread.
    QHash<int, std::pair<QJSValue, QJSValue>> m_waiting;
    int m_next = 1;
    // The PDFs read last, touched only on the one thread of the pool.
    std::shared_ptr<Open> m_open;
    QThreadPool m_pool;
};
