#pragma once

#include <QString>
#include <QStringList>
#include <QtTypes>
#include <functional>

class QCommandLineParser;
class QGuiApplication;
class QQuickWindow;

// What `omabook --screenshot <file>` takes a picture of (#205): the window as
// it opens, or, with --screenshot-view, one of its views brought up first, so
// that pictures of it can be made offscreen, with no desktop and no keys.
namespace ScreenshotView {

// The views there are by name, beside a plugin's own, "<plugin>/<view>".
[[nodiscard]] QStringList names();
// Whether a view is one: a name above, or "<plugin>/<view>".
[[nodiscard]] bool known(const QString &view);
// Brings a view up in the window, of a book where one is named (0 for none):
// beside its page when it is the book open. False when the view isn't there
// (yet): a plugin's, before its plugin is loaded, or one the window hasn't.
[[nodiscard]] bool show(QQuickWindow &window, const QString &view, qint64 book);

// The hidden options --screenshot <file> and --screenshot-view <view>.
void addOptions(QCommandLineParser &arguments);
// When --screenshot was given: shows the view that was asked for (of `book`, 0 for none), gives the window time to draw, saves its
// picture and quits: with 0 when it was saved, else with 1 and why on
// standard error. `window` is asked each time, as the window may be loaded anew.
void take(QGuiApplication &app, const std::function<QQuickWindow *()> &window, const QCommandLineParser &arguments, qint64 book);

} // namespace ScreenshotView
