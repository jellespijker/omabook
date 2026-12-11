#include "scancamera.h"

#include <QCamera>
#include <QCoreApplication>
#include <QEventLoopLocker>
#include <QMediaDevices>
#include <QVideoFrame>
#include <QtConcurrent>
#include <algorithm>
#include <utility>

#include "backend.h"
#include "failure.h"
#include "library.h"
#include "scans.h"

namespace {

using Scans::Finding;

// How a scan of the frames went, said on the window's thread.
struct Made {
    qint64 scan = 0;
    QString said;
    bool waits = false;
    bool wrote = false;
};

// "2 paper copies added. 1 finding waits for you to say what it is."
[[nodiscard]] QString summaryOf(const ScanPipeline::Ran &ran) {
    const auto count = [&ran](Finding::State state) {
        return static_cast<int>(std::ranges::count(ran.scan.findings, state, &Finding::state));
    };
    QStringList said{ScanCamera::tr("%n paper copies added.", "", count(Finding::State::Added))};
    if (const int waiting = count(Finding::State::Waiting); waiting > 0)
        said << ScanCamera::tr("%n findings wait for you to say what they are.", "", waiting);
    if (!ran.problems.isEmpty())
        said << ran.problems.first();
    return said.join(u' ');
}

// Scans the frames the camera took into the library in `root`, on the thread that does the work.
[[nodiscard]] Made madeIn(const QString &root, const CameraScan &camera, const IsbnLookup::Catalogs &catalogs) {
    Library own(root);
    QString error;
    if (!own.open(&error))
        return {.said = error};
    const auto ran = camera.scan(own, catalogs);
    if (!ran)
        return {.said = ran.error().text()};
    return {.scan = ran->scan.id, .said = summaryOf(*ran), .waits = ran->scan.open(), .wrote = true};
}

// The camera to use of those there are: the desktop's default when it is one of them.
[[nodiscard]] QCameraDevice chosen(const QList<QCameraDevice> &cameras) {
    const QCameraDevice preferred = QMediaDevices::defaultVideoInput();
    return cameras.contains(preferred) ? preferred : cameras.first();
}

} // namespace

ScanCamera::ScanCamera(QObject *parent) : QObject(parent), m_cameras([] { return QMediaDevices::videoInputs(); }) {
    connect(&m_look, &QFutureWatcher<CameraScan::Look>::finished, this, &ScanCamera::looked);
}

ScanCamera::~ScanCamera() {
    stop();
    // A frame being looked at is the scan's own, and a scan being written holds a library of its own: both are waited for.
    m_look.waitForFinished();
    for (QFuture<void> &scanning : m_scanning)
        scanning.waitForFinished();
}

QObject *ScanCamera::backend() const { return m_backend; }

void ScanCamera::setBackend(QObject *backend) {
    auto *given = qobject_cast<Backend *>(backend);
    if (given == m_backend)
        return;
    m_backend = given;
    emit backendChanged();
}

void ScanCamera::setOutput(QObject *output) {
    if (output == m_output)
        return;
    m_output = output;
    emit outputChanged();
}

void ScanCamera::setCameras(Cameras cameras) { m_cameras = std::move(cameras); }

void ScanCamera::setCatalogs(IsbnLookup::Catalogs catalogs) { m_catalogs = std::move(catalogs); }

void ScanCamera::setSaid(const QString &said) {
    if (said == m_said)
        return;
    m_said = said;
    emit saidChanged();
}

void ScanCamera::start() {
    stop();
    const QList<QCameraDevice> cameras = m_cameras();
    if (cameras.isEmpty()) {
        setSaid(Failure(Failure::Code::NoCamera).text());
        return;
    }
    setSaid({});
    m_camera = std::make_unique<QCamera>(chosen(cameras));
    // A camera that is there and can't be used (another program has it, say) says why in its own words.
    // Queued: it is let go of once it has said so, not while it is still saying it.
    connect(
        m_camera.get(), &QCamera::errorOccurred, this,
        [this](QCamera::Error /*error*/, const QString &words) {
            stop();
            setSaid(Failure::said(words).text());
        },
        Qt::QueuedConnection);
    m_session.setCamera(m_camera.get());
    if (m_output)
        m_session.setVideoOutput(m_output.data());
    else
        m_session.setVideoSink(&m_sink);
    if (QVideoSink *const sink = m_session.videoSink())
        connect(sink, &QVideoSink::videoFrameChanged, this, &ScanCamera::shown, Qt::UniqueConnection);
    m_camera->start();
    emit runningChanged();
}

void ScanCamera::stop() {
    if (!m_camera)
        return;
    if (QVideoSink *const sink = m_session.videoSink())
        disconnect(sink, &QVideoSink::videoFrameChanged, this, &ScanCamera::shown);
    m_camera->stop();
    m_session.setCamera(nullptr);
    m_camera.reset();
    emit runningChanged();
}

void ScanCamera::shown(const QVideoFrame &frame) {
    // The frame is made a picture only when it will be looked at.
    if (!m_looking)
        see(frame.toImage());
}

void ScanCamera::see(const QImage &frame) {
    if (m_looking || frame.isNull())
        return;
    m_looking = true;
    m_look.setFuture(QtConcurrent::run([this, frame] { return m_scan.look(frame); }));
}

void ScanCamera::looked() {
    // Taken already by finish(), which could not wait for this.
    if (!m_looking)
        return;
    m_looking = false;
    const CameraScan::Look look = m_look.result();
    if (look.seen == CameraScan::Seen::Several) {
        setSaid(tr("Two books are in view. Hold up one at a time."));
        return;
    }
    if (look.seen != CameraScan::Seen::Book)
        return;
    setSaid({});
    m_read << look.isbn;
    emit readChanged();
}

void ScanCamera::finish() {
    stop();
    if (m_looking) {
        m_look.waitForFinished();
        looked();
    }
    const CameraScan taken = std::exchange(m_scan, {});
    if (!m_read.isEmpty()) {
        m_read.clear();
        emit readChanged();
    }
    setSaid({});
    if (taken.photos().empty() || !m_backend || m_backend->library() == nullptr)
        return;
    m_scanning.removeIf([](const QFuture<void> &scanning) { return scanning.isFinished(); });
    if (m_working++ == 0)
        emit busyChanged();
    const QPointer<ScanCamera> self(this);
    m_scanning << QtConcurrent::run([self, root = m_backend->library()->root(), taken, catalogs = m_catalogs] {
        // Closing the window meanwhile leaves the app running until the scan is written.
        const QEventLoopLocker locker;
        const Made made = madeIn(root, taken, catalogs);
        QMetaObject::invokeMethod(qApp, [self, made] {
            if (!self)
                return;
            if (--self->m_working == 0)
                emit self->busyChanged();
            if (made.wrote && self->m_backend)
                self->m_backend->reload();
            emit self->scanned(made.scan, made.said, made.waits);
        });
    });
}
