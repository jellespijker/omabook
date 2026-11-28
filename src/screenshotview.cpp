#include "screenshotview.h"

#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QHash>
#include <QQuickWindow>
#include <QTimer>
#include <QVariant>
#include <chrono>
#include <cstdio>
#include <memory>
#include <print>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

// How long the window has to draw before its picture is taken, how long
// after it opened a view is first asked for, how often it is asked for again,
// and how long it is waited for: a plugin loads beside the window.
constexpr auto drawing = 1500ms;
constexpr auto opening = 500ms;
constexpr auto asking = 200ms;
constexpr auto patience = 10s;

// The views the window shows by a function of its own (Main.qml).
const QHash<QString, const char *> &functions() {
    static const QHash<QString, const char *> table{{u"settings"_s, "showSettings"},   {u"settings/ai"_s, "showAiSettings"},
                                                    {u"help"_s, "showHelp"},           {u"plugins"_s, "showPlugins"},
                                                    {u"themes"_s, "showThemes"},       {u"phones"_s, "showPhones"},
                                                    {u"snapshots"_s, "showSnapshots"}, {u"hubs"_s, "showHubs"}};
    return table;
}

bool showPluginView(const QQuickWindow &window, const QString &view, qint64 book) {
    auto *layer = window.findChild<QObject *>(u"pluginViews"_s);
    const qsizetype slash = view.indexOf('/');
    const QVariant plugin = view.left(slash);
    const QVariant name = view.mid(slash + 1);
    QVariant entry;
    if (!layer || !QMetaObject::invokeMethod(layer, "find", Q_RETURN_ARG(QVariant, entry), Q_ARG(QVariant, plugin), Q_ARG(QVariant, name))
        || entry.isNull())
        return false;
    const QVariantMap given = book > 0 ? QVariantMap{{u"book"_s, book}} : QVariantMap{};
    return QMetaObject::invokeMethod(layer, "show", Q_ARG(QVariant, plugin), Q_ARG(QVariant, name), Q_ARG(QVariant, given),
                                     Q_ARG(QVariant, false));
}

struct Asked {
    QString file;
    QString view; // empty for the window as it opens
    qint64 book = 0;
};

void save(const std::function<QQuickWindow *()> &window, const QString &file) {
    QQuickWindow *shown = window();
    if (shown && shown->grabWindow().save(file)) {
        QCoreApplication::exit(0);
        return;
    }
    std::println(stderr, "omabook: the picture couldn't be saved to {}.", qPrintable(file));
    QCoreApplication::exit(1);
}

} // namespace

QStringList ScreenshotView::names() {
    QStringList all = functions().keys() + QStringList{u"library"_s, u"graph"_s, u"chronology"_s};
    all.sort();
    return all;
}

bool ScreenshotView::known(const QString &view) {
    if (names().contains(view))
        return true;
    const qsizetype slash = view.indexOf('/');
    return slash > 0 && slash < view.size() - 1 && !view.startsWith(u"settings/"_s);
}

bool ScreenshotView::show(QQuickWindow &window, const QString &view, qint64 book) {
    if (view == "library"_L1)
        return true;
    if (view == "graph"_L1)
        return QMetaObject::invokeMethod(&window, "showGraphOf", Q_ARG(QVariant, QString()), Q_ARG(QVariant, book));
    if (view == "chronology"_L1) {
        auto *layer = window.findChild<QObject *>(u"chronologyLayer"_s);
        const QVariant what = book > 0 ? u"book"_s : u"scope"_s;
        const QVariant value = book > 0 ? QVariant(book) : QVariant(QString());
        return layer && QMetaObject::invokeMethod(layer, "show", Q_ARG(QVariant, what), Q_ARG(QVariant, value));
    }
    if (const auto function = functions().constFind(view); function != functions().cend())
        return QMetaObject::invokeMethod(&window, *function);
    return showPluginView(window, view, book);
}

void ScreenshotView::addOptions(QCommandLineParser &arguments) {
    for (QCommandLineOption option : {QCommandLineOption(u"screenshot"_s, u"Save a picture of the window and quit."_s, u"file"_s),
                                      QCommandLineOption(u"screenshot-view"_s, u"The view the picture is of."_s, u"view"_s)}) {
        option.setFlags(QCommandLineOption::HiddenFromHelp);
        arguments.addOption(option);
    }
}

void ScreenshotView::take(QGuiApplication &app, const std::function<QQuickWindow *()> &window, const QCommandLineParser &arguments,
                          qint64 book) {
    if (!arguments.isSet(u"screenshot"_s))
        return;
    const Asked asked{.file = arguments.value(u"screenshot"_s), .view = arguments.value(u"screenshot-view"_s), .book = book};
    const auto takeSoon = [&app, window, file = asked.file] { QTimer::singleShot(drawing, &app, [window, file] { save(window, file); }); };
    if (asked.view.isEmpty()) {
        takeSoon();
        return;
    }
    if (!known(asked.view)) {
        std::println(stderr, "omabook: there is no view \"{}\". The views are {}, and a plugin's as <plugin>/<view>.",
                     qPrintable(asked.view), qPrintable(names().join(u", "_s)));
        QTimer::singleShot(0ms, &app, [] { QCoreApplication::exit(1); });
        return;
    }
    auto *again = new QTimer(&app);
    const auto waited = std::make_shared<QElapsedTimer>();
    waited->start();
    QObject::connect(again, &QTimer::timeout, &app, [again, waited, window, takeSoon, asked] {
        again->setInterval(asking);
        QQuickWindow *shown = window();
        if (shown && show(*shown, asked.view, asked.book)) {
            again->stop();
            takeSoon();
        } else if (waited->durationElapsed() > patience) {
            again->stop();
            std::println(stderr, "omabook: the view \"{}\" didn't come up.", qPrintable(asked.view));
            QCoreApplication::exit(1);
        }
    });
    again->start(opening);
}
