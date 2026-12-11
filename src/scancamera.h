#pragma once

#include <QCameraDevice>
#include <QFutureWatcher>
#include <QImage>
#include <QList>
#include <QMediaCaptureSession>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVideoSink>
#include <functional>
#include <memory>

#include "camerascan.h"
#include "isbnlookup.h"

class Backend;
class QCamera;
class QVideoFrame;

// Books held up to the computer's camera in the window (#388), one by one,
// for their barcodes: what the camera sees is shown, each frame it gives is
// looked at beside the window (CameraScan), and each book read is listed as
// it is read. When the person is done the frames taken are scanned, as one
// scan, beside the window, on a library of its own, and how it went is said;
// what the scan could not settle waits in the review list, as a scan of
// photos does. Where there is no camera, it says so.
class ScanCamera : public QObject {
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ScanCamera)
    // The Backend whose library the scan goes into. Not called `backend`, so
    // a dialog can bind it to the window's `backend` without meaning this property.
    Q_PROPERTY(QObject *source READ backend WRITE setBackend NOTIFY backendChanged)
    // Where what the camera sees is shown: a VideoOutput.
    Q_PROPERTY(QObject *output READ output WRITE setOutput NOTIFY outputChanged)
    // Whether the camera is on.
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    // Whether the frames taken are being scanned.
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // The ISBN of each book read so far, in the order they were held up.
    Q_PROPERTY(QStringList read READ read NOTIFY readChanged)
    // Why the camera can't be used, or what to do for a book to be read, in
    // the window's words; empty when there is nothing to say.
    Q_PROPERTY(QString said READ said NOTIFY saidChanged)

public:
    // The cameras the computer has: QMediaDevices' in the app, the tests' own.
    using Cameras = std::function<QList<QCameraDevice>()>;

    explicit ScanCamera(QObject *parent = nullptr);
    ~ScanCamera() override;

    [[nodiscard]] QObject *backend() const;
    void setBackend(QObject *backend);
    [[nodiscard]] QObject *output() const { return m_output; }
    void setOutput(QObject *output);
    [[nodiscard]] bool running() const noexcept { return m_camera != nullptr; }
    [[nodiscard]] bool busy() const noexcept { return m_working > 0; }
    [[nodiscard]] const QStringList &read() const noexcept { return m_read; }
    [[nodiscard]] const QString &said() const noexcept { return m_said; }

    // In place of the computer's cameras and the catalogs that are on, the tests' own.
    void setCameras(Cameras cameras);
    void setCatalogs(IsbnLookup::Catalogs catalogs);

    // Turns the camera on, the computer's default one; where there is none, says so.
    Q_INVOKABLE void start();
    // Turns the camera off and scans the frames taken, as one scan, when a
    // book was read; scanned() says how it went.
    Q_INVOKABLE void finish();

    // Where the frames come in: each the camera gives, and the tests' pictures.
    // A frame that comes while the one before is still being looked at is
    // passed over: the camera gives more frames than can be looked at.
    void see(const QImage &frame);

signals:
    void backendChanged();
    void outputChanged();
    void runningChanged();
    void busyChanged();
    void readChanged();
    void saidChanged();
    // The frames taken were scanned (`scan` its number), or could not be:
    // `said` in the window's words; `waits` whether any of its findings wait.
    void scanned(qint64 scan, const QString &said, bool waits);

private:
    void stop();
    void shown(const QVideoFrame &frame);
    void looked();
    void setSaid(const QString &said);

    QPointer<Backend> m_backend;
    QPointer<QObject> m_output;
    Cameras m_cameras;
    IsbnLookup::Catalogs m_catalogs;
    QMediaCaptureSession m_session;
    // Where the frames go when nothing shows them.
    QVideoSink m_sink;
    std::unique_ptr<QCamera> m_camera;
    // Looked at on one frame at a time, beside the window; read on the window's thread only between.
    CameraScan m_scan;
    QFutureWatcher<CameraScan::Look> m_look;
    bool m_looking = false;
    QStringList m_read;
    QString m_said;
    // The scans of frames being written, each beside the window.
    int m_working = 0;
    QList<QFuture<void>> m_scanning;
};
