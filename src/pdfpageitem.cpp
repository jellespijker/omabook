#include "pdfpageitem.h"

#include <QFuture>
#include <QLineF>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QtConcurrent/QtConcurrentRun>
#include <chrono>
#include <cmath>
#include <memory>
#include <tuple>

#include "pdfpages.h"
#include "scriptplugins.h"

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

PdfPageItem::PdfPageItem(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    m_settled.setSingleShot(true);
    m_settled.setInterval(120ms);
    connect(&m_settled, &QTimer::timeout, this, &PdfPageItem::draw);
}

void PdfPageItem::setFile(const QString &file) {
    if (file == m_file)
        return;
    m_file = file;
    emit fileChanged();
    if (isComponentComplete())
        open();
}

void PdfPageItem::setPage(int page) {
    if (page == m_page)
        return;
    m_page = page;
    emit pageChanged();
    if (m_pdf)
        turn();
}

void PdfPageItem::componentComplete() {
    QQuickItem::componentComplete();
    open();
}

void PdfPageItem::setStatus(Status status, const QString &error) {
    if (status == m_status && error == m_error)
        return;
    m_status = status;
    m_error = error;
    emit statusChanged();
}

// Opens the file anew, off the window's thread, if the plugin may read it.
void PdfPageItem::open() {
    const quint64 opening = ++m_opening;
    ++m_turn;
    m_pdf.reset();
    m_size = {};
    show({});
    emit loaded();
    if (m_file.isEmpty()) {
        setStatus(Status::Null);
        return;
    }
    // The window's plugins, as the plugin's own QML sees them.
    const QQmlContext *context = qmlContext(this);
    const QObject *backend = context ? context->contextProperty(u"backend"_s).value<QObject *>() : nullptr;
    const auto *plugins = backend ? qobject_cast<ScriptPlugins *>(backend->property("scripts").value<QObject *>()) : nullptr;
    if (!plugins) {
        setStatus(Status::Error, u"There are no plugins here to read a PDF for."_s);
        return;
    }
    const auto real = plugins->fileOfView(context->baseUrl(), m_file);
    if (!real) {
        setStatus(Status::Error, real.error().text());
        return;
    }
    setStatus(Status::Loading);
    // The continuation is all that is wanted of the future.
    std::ignore =
        QtConcurrent::run([path = *real] { return PdfPages::open(path); }).then(this, [this, opening](const PdfPages::Opened &pdf) {
            if (opening != m_opening)
                return;
            if (!pdf) {
                setStatus(Status::Error, pdf.error().text());
                return;
            }
            m_pdf = *pdf;
            turn();
        });
}

// The page asked for, of the file that is open.
void PdfPageItem::turn() {
    ++m_turn;
    show({});
    m_asked = m_seen = 0;
    const bool there = m_page >= 0 && m_page < m_pdf->count();
    m_size = there ? m_pdf->pageSize(m_page) : QSizeF();
    setImplicitSize(m_size.width(), m_size.height());
    emit loaded();
    if (!there) {
        setStatus(Status::Error, u"There is no page %1: the PDF's %2 pages count from 0."_s.arg(m_page).arg(m_pdf->count()));
        return;
    }
    setStatus(Status::Loading);
    draw();
}

void PdfPageItem::show(const QImage &image) {
    if (image.isNull() && m_image.isNull())
        return;
    m_image = image;
    m_changed = true;
    update();
    emit rendered();
}

int PdfPageItem::wantedWidth() const {
    if (!m_pdf || m_size.isEmpty() || !window() || !isVisible() || width() <= 0 || height() <= 0)
        return 0;
    const double shown = QLineF(mapToScene({0, 0}), mapToScene({width(), 0})).length() * window()->effectiveDevicePixelRatio();
    return shown > 0 ? PdfPages::width(m_size, shown) : 0;
}

void PdfPageItem::look() {
    const int wanted = wantedWidth();
    if (wanted == 0 || wanted == m_seen)
        return;
    m_seen = wanted;
    // The first picture of a page at once; a new size once it holds still.
    if (m_image.isNull())
        draw();
    else
        m_settled.start();
}

void PdfPageItem::draw() {
    const int wanted = wantedWidth();
    if (m_drawing || wanted == 0 || wanted == m_asked)
        return;
    m_drawing = true;
    m_asked = m_seen = wanted;
    const quint64 turn = m_turn;
    // The continuation is all that is wanted of the future.
    std::ignore = QtConcurrent::run([pdf = m_pdf, page = m_page, wanted] {
                      return pdf->image(page, wanted);
                  }).then(this, [this, turn](const QImage &image) {
        m_drawing = false;
        if (turn == m_turn) {
            if (image.isNull()) {
                setStatus(Status::Error, u"Page %1 couldn't be drawn."_s.arg(m_page));
                return;
            }
            show(image);
            setStatus(Status::Ready);
        }
        // Another page, or another size, may have been asked for meanwhile.
        draw();
    });
}

void PdfPageItem::geometryChange(const QRectF &now, const QRectF &before) {
    QQuickItem::geometryChange(now, before);
    update();
    look();
}

void PdfPageItem::itemChange(ItemChange change, const ItemChangeData &data) {
    if (change == ItemSceneChange && window())
        disconnect(window(), nullptr, this, nullptr);
    QQuickItem::itemChange(change, data);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access): ItemChangeData is Qt's union, read by the change it is of
    if (change == ItemSceneChange && data.window)
        // A parent's scale says nothing to this item: it is looked at each frame.
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access): as above
        connect(data.window, &QQuickWindow::afterAnimating, this, &PdfPageItem::look, Qt::UniqueConnection);
    else if (change == ItemVisibleHasChanged || change == ItemDevicePixelRatioHasChanged)
        look();
}

QSGNode *PdfPageItem::updatePaintNode(QSGNode *old, [[maybe_unused]] UpdatePaintNodeData *data) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast): the node this item made, Qt's own idiom
    std::unique_ptr<QSGImageNode> node{static_cast<QSGImageNode *>(old)};
    if (m_image.isNull() || width() <= 0 || height() <= 0)
        return nullptr; // what there was goes, with its picture
    if (!node || m_changed) {
        node.reset(window()->createImageNode());
        node->setTexture(window()->createTextureFromImage(m_image));
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        m_changed = false;
    }
    node->setRect(boundingRect());
    return node.release(); // the scene graph's from here
}
