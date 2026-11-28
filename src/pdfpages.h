#pragma once

#include <QByteArray>
#include <QList>
#include <QSizeF>
#include <QString>
#include <expected>
#include <memory>

#include "document.h"
#include "failure.h"

// A PDF's pages as a plugin reads and draws them (#304): their sizes, and one
// as a picture. Every function may be called from any thread, and is meant to
// be called off the window's.
namespace PdfPages {

// The widest a page is drawn, and the most pixels it is drawn with (about
// 128 MB of picture): past these it is drawn smaller and scaled up.
inline constexpr int widest = 6000;
inline constexpr qint64 mostPixels = 32'000'000;

// A PDF opened for its pages alone, to be shared between the threads that
// draw them, or why the file can't be read (not a PDF, locked, no pages).
using Opened = std::expected<std::shared_ptr<const Document>, Failure>;
[[nodiscard]] Opened open(const QString &path);

// Each page's size, in points (1/72 inch).
[[nodiscard]] QList<QSizeF> sizes(const Document &pdf);

// How many pixels wide a page of `size` points is drawn when `wanted` are
// asked for: at least 64, and no more than the limits allow.
[[nodiscard]] int width(QSizeF size, double wanted);

} // namespace PdfPages
