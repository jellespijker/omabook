#pragma once

#include <QImage>
#include <QQuickItem>
#include <QSizeF>
#include <QString>
#include <QTimer>
#include <memory>

#include "document.h"

// One page of a PDF, drawn into the item's rectangle (#304), for a plugin's
// view or panel:
//
//   PdfPage { file: "data/pdfs/slides.pdf"; page: 0; width: 400; height: width * pageSize.height / pageSize.width }
//
// `file` is a path in the folder of the plugin whose QML declares the item,
// which needs the `files` permission. The page is drawn off the window's
// thread, with as many pixels as it takes on screen, and anew once it is
// shown larger or smaller, by its own size, a parent's scale or the screen's;
// what was drawn stays until the new picture is there.
class PdfPageItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QString file READ file WRITE setFile NOTIFY fileChanged)
    Q_PROPERTY(int page READ page WRITE setPage NOTIFY pageChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    // Why status is Error, in English; else empty.
    Q_PROPERTY(QString error READ error NOTIFY statusChanged)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY loaded)
    // The page's size in points; also the item's implicit size.
    Q_PROPERTY(QSizeF pageSize READ pageSize NOTIFY loaded)
    // How many pixels wide the picture shown is; 0 for none.
    Q_PROPERTY(int renderedWidth READ renderedWidth NOTIFY rendered)

public:
    enum class Status { Null, Loading, Ready, Error };
    Q_ENUM(Status)

    explicit PdfPageItem(QQuickItem *parent = nullptr);

    [[nodiscard]] QString file() const { return m_file; }
    void setFile(const QString &file);
    [[nodiscard]] int page() const noexcept { return m_page; }
    void setPage(int page);
    [[nodiscard]] Status status() const noexcept { return m_status; }
    [[nodiscard]] QString error() const { return m_error; }
    [[nodiscard]] int pageCount() const { return m_pdf ? m_pdf->count() : 0; }
    [[nodiscard]] QSizeF pageSize() const noexcept { return m_size; }
    [[nodiscard]] int renderedWidth() const { return m_image.width(); }

signals:
    void fileChanged();
    void pageChanged();
    void statusChanged();
    void loaded();
    void rendered();

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &now, const QRectF &before) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) override;

private:
    void open();
    void turn();
    void show(const QImage &image);
    void setStatus(Status status, const QString &error = {});
    // How many pixels wide the page is to be drawn as it is shown now; 0 while
    // it takes no room, or there is nothing to draw.
    [[nodiscard]] int wantedWidth() const;
    // Looks whether the page is shown at another size than it was drawn for.
    void look();
    void draw();

    QString m_file;
    int m_page = 0;
    Status m_status = Status::Null;
    QString m_error;
    std::shared_ptr<const Document> m_pdf;
    QSizeF m_size;
    QImage m_image;
    // The width asked of the last drawing of this page, and the one last looked at.
    int m_asked = 0;
    int m_seen = 0;
    // Which file and page a drawing under way is of: one of before is dropped.
    quint64 m_opening = 0;
    quint64 m_turn = 0;
    bool m_drawing = false;
    bool m_changed = false; // the picture, since the scene last took it
    // Waits for a zoom to stop before drawing anew.
    QTimer m_settled;
};
