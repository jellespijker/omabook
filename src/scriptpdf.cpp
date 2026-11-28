#include "scriptpdf.h"

#include <QBuffer>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QFuture>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <deque>
#include <tuple>

#include "library.h"
#include "pdfpages.h"
#include "pluginfiles.h"
#include "scriptfiles.h"
#include "scriptplugin.h"

using namespace Qt::StringLiterals;

namespace {

// How many PDFs a plugin has open at once: the one read longest ago goes first.
constexpr std::size_t openAtMost = 4;

} // namespace

std::expected<QString, Failure> ScriptPlugin::fileToRead(const QString &path) const {
    if (!m_manifest.permissions.contains(u"files"_s))
        return std::unexpected(Failure(Failure::Code::PluginMayNotReadFiles));
    QString real = inside(path, false);
    if (real.isEmpty())
        return std::unexpected(Failure(Failure::Code::PluginPathOutside, {path}));
    if (!QFileInfo(real).isFile())
        return std::unexpected(Failure(Failure::Code::PluginFileMissing, {path}));
    return real;
}

struct ScriptPdf::Open {
    struct File {
        QString path;
        QDateTime modified;
        qint64 size = 0;
        std::shared_ptr<const Document> pdf;
    };
    std::deque<File> files; // the one read last at the back

    // The PDF at `path` as it is now, opened once while it stays the same.
    [[nodiscard]] PdfPages::Opened at(const QString &path) {
        const QFileInfo info(path);
        const File wanted{.path = path, .modified = info.lastModified(), .size = info.size(), .pdf = nullptr};
        const auto known = std::ranges::find_if(files, [&wanted](const File &file) {
            return file.path == wanted.path && file.modified == wanted.modified && file.size == wanted.size;
        });
        if (known != files.end()) {
            std::rotate(known, known + 1, files.end());
            return files.back().pdf;
        }
        return PdfPages::open(path).transform([this, &wanted](std::shared_ptr<const Document> pdf) {
            std::erase_if(files, [&wanted](const File &file) { return file.path == wanted.path; });
            if (files.size() >= openAtMost)
                files.pop_front();
            files.push_back({.path = wanted.path, .modified = wanted.modified, .size = wanted.size, .pdf = pdf});
            return pdf;
        });
    }
};

// What reading came to: page sizes as JSON, a PNG, or why neither.
struct ScriptPdf::Answer {
    QString json;
    QByteArray png;
    QString problem;
};

ScriptPdf::ScriptPdf(ScriptPlugin *plugin, ScriptFiles &files) : m_plugin(plugin), m_files(files), m_open(std::make_shared<Open>()) {
    m_pool.setMaxThreadCount(1);
}

// What waits for the thread is dropped; what it reads now is waited for.
ScriptPdf::~ScriptPdf() { m_pool.clear(); }

std::expected<QString, Failure> ScriptPdf::asked(const QString &path, int held) const {
    if (held == 0)
        return m_plugin->fileToRead(path);
    if (const std::optional<QString> picked = m_files.heldPath(held))
        return *picked;
    return std::unexpected(Failure(Failure::Code::PluginFileNotHeld));
}

void ScriptPdf::read(const QString &path, int held, std::function<Answer(Open &, const QString &)> work, const QJSValue &answered,
                     const QJSValue &refused) {
    const std::expected<QString, Failure> file = asked(path, held);
    if (!file) {
        m_plugin->m_engine.throwError(file.error().text());
        return;
    }
    const int number = m_next++;
    m_waiting.insert(number, {answered, refused});
    m_plugin->busy(1);
    // The continuation is all that is wanted of the future.
    std::ignore = QtConcurrent::run(&m_pool, [open = m_open, work = std::move(work), real = *file] {
                      return work(*open, real);
                  }).then(this, [this, number](const Answer &answer) { tell(number, answer); });
}

void ScriptPdf::tell(int number, const Answer &answer) {
    const auto [answered, refused] = m_waiting.take(number);
    QString problem;
    if (!answer.problem.isEmpty())
        m_plugin->call(refused, {QJSValue(answer.problem)}, &problem);
    else if (!answer.png.isEmpty())
        m_plugin->call(answered, {m_plugin->m_engine.toScriptValue(answer.png)}, &problem);
    else
        m_plugin->call(answered, {QJSValue(answer.json)}, &problem);
    if (!problem.isEmpty())
        m_plugin->report(problem);
    m_plugin->busy(-1);
}

void ScriptPdf::info(const QString &path, int held, const QJSValue &answered, const QJSValue &refused) {
    read(
        path, held,
        [](Open &open, const QString &file) -> Answer {
            const PdfPages::Opened pdf = open.at(file);
            if (!pdf)
                return {.json = {}, .png = {}, .problem = pdf.error().text()};
            QJsonArray pages;
            for (const QSizeF &size : PdfPages::sizes(**pdf))
                pages << QJsonObject{{"width", size.width()}, {"height", size.height()}};
            return {.json = QString::fromUtf8(QJsonDocument(QJsonObject{{"pages", pages}}).toJson(QJsonDocument::Compact)),
                    .png = {},
                    .problem = {}};
        },
        answered, refused);
}

void ScriptPdf::render(const QString &path, int held, int page, double width, const QJSValue &answered, const QJSValue &refused) {
    read(
        path, held,
        [page, width](Open &open, const QString &file) -> Answer {
            const auto refuse = [](const QString &why) { return Answer{.json = {}, .png = {}, .problem = why}; };
            const PdfPages::Opened pdf = open.at(file);
            if (!pdf)
                return refuse(pdf.error().text());
            if (page < 0 || page >= (*pdf)->count())
                return refuse(u"There is no page %1: the PDF's %2 pages count from 0."_s.arg(page).arg((*pdf)->count()));
            const QSizeF size = (*pdf)->pageSize(page);
            const QImage image = (*pdf)->image(page, PdfPages::width(size, width > 0 ? width : 2 * size.width()));
            Answer answer;
            QBuffer buffer(&answer.png);
            if (image.isNull() || !buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG"))
                return refuse(u"Page %1 couldn't be drawn."_s.arg(page));
            return answer;
        },
        answered, refused);
}

double ScriptPdf::copyBook(double book, const QString &path) {
    const auto fail = [this](const QString &why) {
        m_plugin->m_engine.throwError(why);
        return -1.0;
    };
    const Library *library = m_plugin->m_services.library ? m_plugin->m_services.library() : nullptr;
    const auto id = static_cast<qint64>(book);
    if (!library || !library->book(id))
        return fail(u"There is no book %1 in the library."_s.arg(id));
    const QList<FormatFile> files = library->formatFiles(id);
    const auto pdf = std::ranges::find(files, u"pdf"_s, &FormatFile::format);
    if (pdf == files.end())
        return fail(u"Book %1 has no PDF."_s.arg(id));
    QFile file(pdf->path);
    if (file.size() > PluginFiles::maxFileBytes)
        return fail(u"Book %1's PDF is larger than the %2 MB a file of a plugin's holds."_s.arg(id).arg(PluginFiles::maxFileBytes
                                                                                                        / (qint64{1024} * 1024)));
    if (!file.open(QIODevice::ReadOnly))
        return fail(u"Book %1's PDF can't be read."_s.arg(id));
    const QByteArray bytes = file.readAll();
    // Held to the limits, and to data/, as any write of the plugin's is.
    return m_files.writeBytes(path, bytes) ? static_cast<double>(bytes.size()) : -1.0;
}
