// A PDF's pages as a plugin reads and shows them (#304): their sizes, a page
// as a PNG, a book's PDF copied into data/, and the PdfPage item in a
// plugin's own QML, drawn at the size it is shown; none of it past the
// plugin's folder or without the files permission.

#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPdfWriter>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>
#include <optional>

#include "fixtures.h"
#include "graphmodel.h"
#include "library.h"
#include "pdfpages.h"
#include "scriptdesk.h"
#include "scriptplugin.h"
#include "scriptplugins.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

// Two pages of A5 (420 by 595 points): the first red all over, the second blue.
bool colouredPdf(const QString &path) {
    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A5));
    writer.setPageMargins(QMarginsF());
    QPainter painter(&writer);
    painter.fillRect(QRect(0, 0, writer.width(), writer.height()), Qt::red);
    writer.newPage();
    painter.fillRect(QRect(0, 0, writer.width(), writer.height()), Qt::blue);
    return painter.end();
}

// A desktop whose person picks the file a test says, having just acted.
class Desk : public ScriptDesk {
public:
    QString file;
    [[nodiscard]] bool justActed() const override { return true; }
    void pickFiles(const QStringList &, bool, const std::function<void(const QStringList &)> &picked) override { picked({file}); }
    [[nodiscard]] QString clipboardText() const override { return {}; }
    void setClipboardText(const QString &) override {}
    [[nodiscard]] QImage clipboardImage() const override { return {}; }
    void setClipboardImage(const QImage &) override {}
};

constexpr const char *reader = R"(
function info(file) { return omabook.pdf.info(file); }
function render(file, page, options) {
    return omabook.pdf.render(file, page, options).then(function (png) {
        omabook.files.write("data/page.png", png);
        return png.byteLength;
    });
}
function picked() {
    return omabook.ui.pickFile({kinds: [".pdf"]}).then(function (file) {
        return omabook.pdf.info(file).then(function (pdf) {
            return omabook.pdf.render(file, 1, {width: 100}).then(function (png) {
                omabook.files.write("data/page.png", png);
                return pdf.pages.length;
            });
        });
    });
}
function copy(book, path) { return omabook.pdf.copyBook(book, path); }
)";

struct Bench {
    QTemporaryDir dir;
    Settings settings{dir.filePath("config.json")};
    Library library{dir.filePath("Library")};
    Desk desk;
    QString folder = dir.filePath("plugins/notes");

    bool open() {
        return library.open() && QDir().mkpath(folder + "/data") && colouredPdf(folder + "/data/two.pdf")
               && colouredPdf(dir.filePath("outside.pdf"));
    }
    bool write(const QByteArray &script, const QStringList &permissions = {"files"}) const {
        const QJsonObject manifest{
            {"name", "Notes"}, {"version", "1.0"}, {"script", "main.js"}, {"permissions", QJsonArray::fromStringList(permissions)}};
        return Fixtures::write(folder + "/plugin.json", QJsonDocument(manifest).toJson()) && Fixtures::write(folder + "/main.js", script);
    }
    std::unique_ptr<ScriptPlugin> plugin(const QStringList &permissions = {"files"}) {
        if (!write(reader, permissions))
            return nullptr;
        ScriptServices services;
        services.settings = &settings;
        services.library = [this] { return &library; };
        services.desk = &desk;
        auto made = std::make_unique<ScriptPlugin>(ScriptManifest::read(folder), services);
        QString problem;
        return made->load(&problem) ? std::move(made) : nullptr;
    }
    [[nodiscard]] QImage drawn() const { return QImage(folder + "/data/page.png"); }
};

struct Answer {
    QJsonValue result;
    QString problem;
};
Answer called(ScriptPlugin &plugin, const QString &function, const QJsonArray &arguments = {}) {
    std::optional<Answer> answer;
    plugin.callFunction(function, arguments,
                        [&answer](const QJsonValue &result, const QString &problem) { answer = Answer{result, problem}; });
    if (!QTest::qWaitFor([&answer] { return answer.has_value(); }, 10000))
        return {{}, "no answer"};
    return *answer;
}

// A plugin's page in a window, declared by `file` with the plugins' context
// a view has.
struct Shown {
    // The backend a plugin's QML sees, as far as PdfPage asks it.
    QObject backend;
    QQmlEngine engine;
    QQuickWindow window;
    std::unique_ptr<QQuickItem> root;
    QString problem;

    bool show(ScriptPlugins &plugins, const QString &file) {
        backend.setProperty("scripts", QVariant::fromValue<QObject *>(&plugins));
        engine.rootContext()->setContextProperty("backend", &backend);
        QQmlComponent component(&engine, QUrl::fromLocalFile(file));
        root.reset(qobject_cast<QQuickItem *>(component.create()));
        problem = component.errorString();
        if (!root)
            return false;
        window.resize(900, 1300);
        root->setParentItem(window.contentItem());
        window.show();
        return true;
    }
    [[nodiscard]] QQuickItem *page() const { return root->findChild<QQuickItem *>("paper"); }
};

constexpr const char *view = R"(import QtQuick
import Omabook

Item {
    width: 800
    height: 1200
    property alias zoom: holder.scale
    Item {
        id: holder
        transformOrigin: Item.TopLeft
        PdfPage {
            objectName: "paper"
            file: "data/two.pdf"
            width: 200
            height: pageSize.width > 0 ? width * pageSize.height / pageSize.width : width
        }
    }
}
)";

int statusOf(const QQuickItem &page) { return page.property("status").toInt(); }
constexpr int ready = 2, failed = 3;

} // namespace

class PluginPdfTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { registerGraphTypes(); }

    void thePagesAreAsLargeAsTheyAre() {
        Bench bench;
        QVERIFY(bench.open());
        const auto plugin = bench.plugin();
        QVERIFY(plugin);
        const Answer answer = called(*plugin, "info", {"data/two.pdf"});
        QVERIFY2(answer.problem.isEmpty(), qPrintable(answer.problem));
        const QJsonArray pages = answer.result.toObject().value("pages").toArray();
        QCOMPARE(pages.size(), 2);
        QVERIFY(std::abs(pages.at(0).toObject().value("width").toDouble() - 420) <= 1);
        QVERIFY(std::abs(pages.at(0).toObject().value("height").toDouble() - 595) <= 1);
    }

    void aPageIsDrawnAsAPng() {
        Bench bench;
        QVERIFY(bench.open());
        const auto plugin = bench.plugin();
        QVERIFY(plugin);
        Answer answer = called(*plugin, "render", {"data/two.pdf", 0, QJsonObject{{"width", 300}}});
        QVERIFY2(answer.problem.isEmpty(), qPrintable(answer.problem));
        QCOMPARE(bench.drawn().width(), 300);
        QVERIFY(std::abs(bench.drawn().height() - 425) <= 2);
        QCOMPARE(bench.drawn().pixelColor(150, 200), QColor(Qt::red));
        // Twice its points when no width is asked.
        answer = called(*plugin, "render", {"data/two.pdf", 1});
        QVERIFY2(answer.problem.isEmpty(), qPrintable(answer.problem));
        QVERIFY(std::abs(bench.drawn().width() - 840) <= 2);
        QCOMPARE(bench.drawn().pixelColor(400, 500), QColor(Qt::blue));
        QVERIFY(called(*plugin, "render", {"data/two.pdf", 2}).problem.contains("There is no page 2"));
        QVERIFY(called(*plugin, "render", {"data/two.pdf", 0.5}).problem.contains("number of a page"));
    }

    void aPictureOfAPageHasItsLimits() {
        QCOMPARE(PdfPages::width({420, 595}, 10), 64);
        QCOMPARE(PdfPages::width({595, 420}, 100000), PdfPages::widest);
        const int tall = PdfPages::width({420, 595}, 100000);
        QVERIFY(tall < PdfPages::widest && qint64{tall} * tall * 595 / 420 <= PdfPages::mostPixels);
    }

    void aPickedPdfIsRead() {
        Bench bench;
        QVERIFY(bench.open());
        bench.desk.file = bench.dir.filePath("outside.pdf");
        const auto plugin = bench.plugin();
        QVERIFY(plugin);
        const Answer answer = called(*plugin, "picked");
        QVERIFY2(answer.problem.isEmpty(), qPrintable(answer.problem));
        QCOMPARE(answer.result.toInt(), 2);
        QCOMPARE(bench.drawn().width(), 100);
    }

    void onlyItsOwnFilesAndPdfsAreRead() {
        Bench bench;
        QVERIFY(bench.open());
        QVERIFY(QFile::link(bench.dir.filePath("outside.pdf"), bench.folder + "/data/link.pdf"));
        QVERIFY(Fixtures::write(bench.folder + "/data/words.pdf", "no PDF at all"));
        const auto plugin = bench.plugin();
        QVERIFY(plugin);
        for (const QString &path : {u"../../outside.pdf"_s, bench.dir.filePath("outside.pdf"), u"data/link.pdf"_s}) {
            QVERIFY2(called(*plugin, "info", {path}).problem.contains("outside the plugin's folder"), qPrintable(path));
            QVERIFY2(called(*plugin, "render", {path, 0}).problem.contains("outside the plugin's folder"), qPrintable(path));
        }
        QVERIFY(called(*plugin, "info", {"data/none.pdf"}).problem.contains("There is no file"));
        QVERIFY(!called(*plugin, "info", {"data/words.pdf"}).problem.isEmpty());
        QVERIFY(called(*plugin, "info", {QJsonObject{{"name", "forged"}}}).problem.contains("should be a path"));
        // Without the permission there is nothing to ask.
        const auto unpermitted = bench.plugin({});
        QVERIFY(unpermitted);
        QVERIFY(!unpermitted->surface().contains("pdf.info"));
        QVERIFY(!unpermitted->surface().contains("pdf.render"));
        QVERIFY(!unpermitted->surface().contains("pdf.copyBook"));
    }

    void aBooksPdfIsCopiedIntoData() {
        Bench bench;
        QVERIFY(bench.open());
        const qint64 book = bench.library.add(bench.dir.filePath("outside.pdf")).id;
        QVERIFY(Fixtures::epub(bench.dir.filePath("book.epub"), "No Pages"));
        const qint64 epub = bench.library.add(bench.dir.filePath("book.epub")).id;
        QVERIFY(book > 0 && epub > 0);
        const auto plugin = bench.plugin();
        QVERIFY(plugin);
        const Answer answer = called(*plugin, "copy", {book, "data/pdfs/book.pdf"});
        QVERIFY2(answer.problem.isEmpty(), qPrintable(answer.problem));
        const QString copy = bench.folder + "/data/pdfs/book.pdf";
        QCOMPARE(answer.result.toInteger(), QFileInfo(copy).size());
        QCOMPARE(Library::hashFile(copy), bench.library.formatFiles(book).first().hash);
        QVERIFY(called(*plugin, "copy", {epub, "data/pdfs/no.pdf"}).problem.contains("has no PDF"));
        QVERIFY(called(*plugin, "copy", {9999, "data/pdfs/no.pdf"}).problem.contains("There is no book"));
        QVERIFY(called(*plugin, "copy", {book, "main.js"}).problem.contains("can't be written"));
        QVERIFY(called(*plugin, "copy", {book, "data/../../escaped.pdf"}).problem.contains("can't be written"));
        QVERIFY(!QFileInfo::exists(bench.dir.filePath("plugins/escaped.pdf")));
    }

    void aPdfPageIsShownAtTheSizeItIsShown() {
        Bench bench;
        QVERIFY(bench.open() && bench.write("var loaded = true;"));
        QVERIFY(Fixtures::write(bench.folder + "/View.qml", view));
        ScriptPlugins plugins({}, bench.dir.filePath("plugins"), nullptr, false);
        Shown shown;
        QVERIFY2(shown.show(plugins, bench.folder + "/View.qml"), qPrintable(shown.problem));
        QQuickItem *page = shown.page();
        QVERIFY(page);
        QTRY_COMPARE_WITH_TIMEOUT(statusOf(*page), ready, 10000);
        QCOMPARE(page->property("pageCount").toInt(), 2);
        QVERIFY(std::abs(page->implicitWidth() - 420) <= 1);
        const double ratio = shown.window.effectiveDevicePixelRatio();
        QCOMPARE(page->property("renderedWidth").toInt(), qRound(200 * ratio));
        QTRY_COMPARE(shown.window.grabWindow().pixelColor(qRound(100 * ratio), qRound(100 * ratio)), QColor(Qt::red));
        // Zoomed by a parent, then given more room: drawn anew, sharp.
        QVERIFY(shown.root->setProperty("zoom", 3.0));
        QTRY_COMPARE_WITH_TIMEOUT(page->property("renderedWidth").toInt(), qRound(600 * ratio), 10000);
        page->setWidth(250);
        QTRY_COMPARE_WITH_TIMEOUT(page->property("renderedWidth").toInt(), qRound(750 * ratio), 10000);
        // Another page.
        QVERIFY(page->setProperty("page", 1));
        QTRY_COMPARE_WITH_TIMEOUT(statusOf(*page), ready, 10000);
        QTRY_COMPARE(shown.window.grabWindow().pixelColor(qRound(100 * ratio), qRound(100 * ratio)), QColor(Qt::blue));
        QVERIFY(page->setProperty("page", 7));
        QCOMPARE(statusOf(*page), failed);
        QCOMPARE(page->property("renderedWidth").toInt(), 0);
        QVERIFY(page->setProperty("page", 0));
        QTRY_COMPARE_WITH_TIMEOUT(statusOf(*page), ready, 10000);
        // A file out of the plugin's folder is not read.
        QVERIFY(page->setProperty("file", bench.dir.filePath("outside.pdf")));
        QCOMPARE(statusOf(*page), failed);
        QVERIFY(page->property("error").toString().contains("outside the plugin's folder"));
        QCOMPARE(page->property("pageCount").toInt(), 0);
        // Gone while it is being drawn.
        QVERIFY(page->setProperty("file", u"data/two.pdf"_s));
        shown.root.reset();
        QTest::qWait(200);
    }

    void aPdfPageNeedsAPluginThatMayReadFiles_data() {
        QTest::addColumn<QStringList>("permissions");
        QTest::addColumn<bool>("ownFolder");
        QTest::addColumn<QString>("why");
        QTest::newRow("without the files permission") << QStringList() << true << u"files permission"_s;
        QTest::newRow("declared outside any plugin") << QStringList{"files"} << false << u"Only the QML of a script plugin"_s;
    }
    void aPdfPageNeedsAPluginThatMayReadFiles() {
        QFETCH(const QStringList, permissions);
        QFETCH(const bool, ownFolder);
        QFETCH(const QString, why);
        Bench bench;
        QVERIFY(bench.open() && bench.write("var loaded = true;", permissions));
        const QString file = ownFolder ? bench.folder + "/View.qml" : bench.dir.filePath("View.qml");
        QVERIFY(Fixtures::write(file, view));
        ScriptPlugins plugins({}, bench.dir.filePath("plugins"), nullptr, false);
        Shown shown;
        QVERIFY2(shown.show(plugins, file), qPrintable(shown.problem));
        QCOMPARE(statusOf(*shown.page()), failed);
        QVERIFY2(shown.page()->property("error").toString().contains(why), qPrintable(shown.page()->property("error").toString()));
    }
};

QTEST_MAIN(PluginPdfTests)
#include "pluginpdf_tests.moc"
