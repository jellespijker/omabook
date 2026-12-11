#include "scandesk.h"

#include <QCoreApplication>
#include <QEventLoopLocker>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QPointer>
#include <QRectF>
#include <QtConcurrent>
#include <algorithm>
#include <expected>
#include <utility>
#include <variant>

#include "airegistry.h"
#include "barcodereader.h"
#include "graph.h"
#include "isbnlookup.h"
#include "library.h"
#include "papercopies.h"
#include "scanfiles.h"
#include "scanpipeline.h"
#include "scans.h"
#include "scansettling.h"
#include "settings.h"
#include "spinereader.h"
#include "spots.h"
#include "videoframes.h"

using namespace Qt::StringLiterals;

namespace {

using Scans::Finding;

// What was read off a spine, in the window's words (#385).
[[nodiscard]] QString spineText(const Scans::SpineRead &spine) {
    if (spine.title.isEmpty())
        return ScanDesk::tr("Spine: nothing could be read");
    // "Spine: “The Left Hand of…”", read only in part.
    const QString title = spine.partly ? ScanDesk::tr("“%1…”").arg(spine.title) : ScanDesk::tr("“%1”").arg(spine.title);
    // "Spine: “Dune” by Frank Herbert"
    return spine.author.isEmpty() ? ScanDesk::tr("Spine: %1").arg(title) : ScanDesk::tr("Spine: %1 by %2").arg(title, spine.author);
}

// What was read at a place, in the window's words: a closed set, one kind for each kind of reader.
[[nodiscard]] QString readText(const Scans::Read &read) {
    if (const auto *const spine = std::get_if<Scans::SpineRead>(&read))
        return spineText(*spine);
    // "Barcode: ISBN 9780306406157"
    return ScanDesk::tr("Barcode: ISBN %1").arg(Scans::isbnOf(read));
}

// Why a finding waits, in the window's words.
[[nodiscard]] QString whyText(Finding::Why why) {
    switch (why) {
    case Finding::Why::Unknown:
        return ScanDesk::tr("No catalog knows it. Type its ISBN or its title, or add the title as you typed it.");
    case Finding::Why::NotLookedUp:
        return ScanDesk::tr("No catalog could be asked. Are the metadata plugins on, and is there a network?");
    case Finding::Why::Several:
        return ScanDesk::tr("The catalogs know several books by that title. Type its ISBN.");
    case Finding::Why::Moved:
        return ScanDesk::tr("Its book has a copy that stands elsewhere. Did that one move here, or is this a second copy?");
    case Finding::Why::Unread:
        return ScanDesk::tr("No title could be read on this spine. Type its title, or dismiss it.");
    case Finding::Why::Partly:
        return ScanDesk::tr("Only part of the title could be read. Type the whole title, or dismiss it.");
    case Finding::Why::None:
        break;
    }
    return ScanDesk::tr("It waits for you to say what it is.");
}

// The title of the book a paper copy is of, while the copy is there.
[[nodiscard]] QString titleOf(const Library &library, qint64 copy) {
    const auto kept = PaperCopies::copy(library, copy);
    const auto book = kept ? library.book(kept->book) : std::nullopt;
    return book ? book->meta.title : QString();
}

// Why a finding waits, in the window's words, and of one that may be a copy
// that moved, which copy and from where to where (#399).
[[nodiscard]] QString whyText(const Library &library, const Finding &finding, const Scans::Photo &photo) {
    const auto copy = finding.why == Finding::Why::Moved ? PaperCopies::copy(library, finding.copy) : std::nullopt;
    if (!copy)
        return whyText(finding.why);
    const SpotTree spots(library);
    // "Your copy of “Physics” stands in Attic. Did it move here, to Study › Shelf 2, or is this a second copy?"
    return ScanDesk::tr("Your copy of “%1” stands in %2. Did it move here, to %3, or is this a second copy?")
        .arg(titleOf(library, copy->id), spots.pathText(copy->details.spot), spots.pathText(photo.spot));
}

// A place in a photo, measured in its width (Reading::area), in its pixels.
[[nodiscard]] QVariantMap pixelsOf(const QRectF &area, const Scans::Photo &photo) {
    const qreal across = photo.size.width();
    return {{u"x"_s, area.x() * across},
            {u"y"_s, area.y() * across},
            {u"width"_s, area.width() * across},
            {u"height"_s, area.height() * across}};
}

// The photo's file as the window loads it, a URL: empty while it is still to come from another computer.
[[nodiscard]] QString fileOf(const Scans::Photo &photo) {
    return QFileInfo::exists(photo.file) ? QUrl::fromLocalFile(photo.file).toString() : QString();
}

// How a scan went, said on the window's thread.
struct Ran {
    qint64 scan = 0;
    QString said;
    bool waits = false;
    bool wrote = false;
    bool added = false; // a correction that made a paper copy
};

// "3 paper copies added. 1 finding waits for you to say what it is."
[[nodiscard]] QString summaryOf(const Scans::Scan &scan, const QStringList &problems, bool spines) {
    const auto count = [&scan](Finding::State state) {
        return static_cast<int>(std::ranges::count(scan.findings, state, &Finding::state));
    };
    const int waiting = count(Finding::State::Waiting);
    if (scan.findings.isEmpty())
        return spines ? ScanDesk::tr("No spine was seen in the photos.") : ScanDesk::tr("No book's barcode was seen in the photos.");
    QStringList said{ScanDesk::tr("%n paper copies added.", "", count(Finding::State::Added))};
    // Copies a scan of their spot saw where they stand (#399).
    if (const int seen = count(Finding::State::Seen); seen > 0)
        said << ScanDesk::tr("%n copies seen where they stand.", "", seen);
    if (waiting > 0)
        said << ScanDesk::tr("%n findings wait for you to say what they are.", "", waiting);
    if (!problems.isEmpty())
        said << problems.first();
    return said.join(u' ');
}

// Reads the photos and videos in `files` into a scan of the library in
// `root`, for their spines, with the settings in `settingsFile`, or their
// barcodes; on the thread that does the work.
[[nodiscard]] Ran scannedIn(const QString &root, const QStringList &files, const QString &settingsFile, bool spines) {
    // Where no model may see the photos, nothing is let in or written.
    const Settings settings(settingsFile);
    if (spines)
        if (const auto route = AiRegistry::seeing(settings); !route)
            return {.said = route.error().text()};
    const auto pictures = ScanFiles::admit(files);
    if (!pictures)
        return {.said = pictures.error().text()};
    Library own(root);
    QString error;
    if (!own.open(&error))
        return {.said = error};
    const auto ran = ScanPipeline::run(own, pictures->photos, spines ? SpineReader::with(settings) : Scans::Reader(BarcodeReader::read), {},
                                       {}, pictures->takes);
    if (!ran)
        return {.said = ran.error().text()};
    // How each book that gained a copy is held, as the graph says it, as the command does.
    for (const Scans::Came &came : Scans::books(own, ran->scan))
        Graph(own).bookNode(came.book);
    return {.scan = ran->scan.id, .said = summaryOf(ran->scan, ran->problems, spines), .waits = ran->scan.open(), .wrote = true};
}

// What was typed of a finding: an ISBN when it is one, else a title.
[[nodiscard]] ScanSettling::Typed typedAs(const QString &typed, bool asTyped) {
    if (!asTyped && IsbnLookup::isbn13(typed))
        return ScanSettling::Isbn{.isbn = typed};
    return ScanSettling::Title{.title = typed.trimmed(), .authors = {}, .asTyped = asTyped};
}

// Looks a correction up and does what it says, on the thread that does the work.
[[nodiscard]] Ran correctedIn(const QString &root, qint64 finding, const ScanSettling::Typed &typed) {
    Library own(root);
    QString error;
    if (!own.open(&error))
        return {.said = error};
    const auto settled = ScanSettling::correct(own, finding, typed);
    if (!settled)
        return {.said = settled.error().text()};
    if (settled->finding.state != Finding::State::Added) {
        const QString why = whyText(settled->finding.why);
        return {.said = settled->problems.isEmpty() ? why : why + u' ' + settled->problems.first(), .waits = true, .wrote = true};
    }
    Graph(own).bookNode(settled->book);
    const QString title = own.book(settled->book).transform([](const Book &book) { return book.meta.title; }).value_or(QString());
    // "Added “Moss” as a new book, with a paper copy."
    return {.said = settled->newBook ? ScanDesk::tr("Added “%1” as a new book, with a paper copy.").arg(title)
                                     : ScanDesk::tr("Added a paper copy of “%1”.").arg(title),
            .wrote = true,
            .added = true};
}

} // namespace

ScanDesk::ScanDesk(LibraryOf library, FilePicker *picker, const Settings *settings, QObject *parent)
    : QObject(parent), m_library(std::move(library)), m_picker(picker), m_settings(settings) {
    connect(m_picker, &FilePicker::picked, this, [this](FilePicker::Purpose purpose, const QList<QUrl> &urls) {
        if (purpose == FilePicker::ScanPhotos)
            scan(urls, m_spines);
    });
}

ScanDesk::~ScanDesk() {
    // The workers hold libraries of their own, and are waited for.
    for (QFuture<void> &work : m_work)
        work.waitForFinished();
}

void ScanDesk::pickPhotos(bool spines) {
    m_spines = spines;
    m_picker->pick(FilePicker::ScanPhotos);
}

QList<QUrl> ScanDesk::takePhotos(const QList<QUrl> &urls) {
    const QMimeDatabase types;
    QList<QUrl> photos;
    QList<QUrl> videos;
    QList<QUrl> rest;
    for (const QUrl &url : urls) {
        if (!url.isLocalFile())
            rest << url;
        else if (VideoFrames::isVideo(url.toLocalFile()))
            videos << url;
        else
            (types.mimeTypeForFile(url.toLocalFile()).name().startsWith("image/"_L1) ? photos : rest) << url;
    }
    if (!photos.isEmpty())
        scan(photos);
    // A video is panned along a cabinet, whose spines are read (#387).
    if (!videos.isEmpty())
        scan(videos, true);
    return rest;
}

void ScanDesk::working() {
    m_work.removeIf([](const QFuture<void> &work) { return work.isFinished(); });
    if (m_working++ == 0)
        emit busyChanged();
}

void ScanDesk::worked(bool written) {
    if (--m_working == 0)
        emit busyChanged();
    if (!written)
        return;
    ++m_revision;
    emit changed();
    emit wrote();
}

void ScanDesk::scan(const QList<QUrl> &urls, bool spines) {
    const Library *const library = m_library();
    if (library == nullptr || urls.isEmpty())
        return;
    QStringList files;
    for (const QUrl &url : urls)
        files << url.toLocalFile();
    working();
    const QPointer<ScanDesk> self(this);
    const QString settingsFile = m_settings != nullptr ? m_settings->file() : QString();
    m_work << QtConcurrent::run([self, root = library->root(), files, settingsFile, spines] {
        // Closing the window meanwhile leaves the app running until the scan is written.
        const QEventLoopLocker locker;
        const Ran ran = scannedIn(root, files, settingsFile, spines);
        QMetaObject::invokeMethod(qApp, [self, ran] {
            if (!self)
                return;
            self->worked(ran.wrote);
            emit self->scanned(ran.scan, ran.said, ran.waits);
        });
    });
}

QVariantList ScanDesk::waiting() const {
    const Library *const library = m_library();
    QVariantList listed;
    if (library == nullptr)
        return listed;
    for (const Scans::Scan &scan : Scans::all(*library))
        for (const Finding &finding : scan.findings) {
            if (finding.state != Finding::State::Waiting)
                continue;
            const auto photo = std::ranges::find(scan.photos, finding.photo, &Scans::Photo::id);
            if (photo == scan.photos.end())
                continue;
            listed << QVariantMap{{u"id"_s, finding.id},
                                  {u"scan"_s, scan.id},
                                  {u"read"_s, readText(finding.read)},
                                  {u"why"_s, whyText(*library, finding, *photo)},
                                  {u"reason"_s, finding.toJson().value("why"_L1).toString()},
                                  {u"file"_s, fileOf(*photo)},
                                  {u"crop"_s, pixelsOf(finding.area, *photo)}};
        }
    return listed;
}

void ScanDesk::correct(qint64 finding, const QString &typed, bool asTyped) {
    const Library *const library = m_library();
    if (library == nullptr)
        return;
    working();
    const QPointer<ScanDesk> self(this);
    m_work << QtConcurrent::run([self, root = library->root(), finding, typed = typedAs(typed, asTyped)] {
        const QEventLoopLocker locker;
        const Ran ran = correctedIn(root, finding, typed);
        QMetaObject::invokeMethod(qApp, [self, finding, ran] {
            if (!self)
                return;
            self->worked(ran.wrote);
            emit self->corrected(finding, ran.said, ran.added);
        });
    });
}

QString ScanDesk::dismiss(qint64 finding) {
    const Library *const library = m_library();
    if (library == nullptr)
        return {};
    const auto dismissed = Scans::dismiss(*library, finding);
    if (!dismissed)
        return dismissed.error().text();
    ++m_revision;
    emit changed();
    return {};
}

QString ScanDesk::answer(qint64 finding, bool moved) {
    const Library *const library = m_library();
    if (library == nullptr)
        return {};
    const auto settled = ScanSettling::answer(*library, finding, moved ? ScanSettling::Answer::Moved : ScanSettling::Answer::Second);
    if (!settled)
        return settled.error().text();
    ++m_revision;
    emit changed();
    emit wrote();
    const QString title = titleOf(*library, settled->finding.copy);
    if (!moved)
        return tr("Added a paper copy of “%1”.").arg(title);
    const auto photo = Scans::photo(*library, settled->finding.photo);
    // "“Physics” stands in Study › Shelf 2 from now on."
    return tr("“%1” stands in %2 from now on.").arg(title, SpotTree(*library).pathText(photo ? photo->spot : QString()));
}

QVariantMap ScanDesk::where(qint64 copy) const {
    const Library *const library = m_library();
    const auto finding = library == nullptr ? std::nullopt : Scans::findingOf(*library, copy);
    const auto photo = finding ? Scans::photo(*library, finding->photo) : std::nullopt;
    if (!photo)
        return {};
    return {{u"file"_s, fileOf(*photo)},
            {u"width"_s, photo->size.width()},
            {u"height"_s, photo->size.height()},
            {u"region"_s, pixelsOf(finding->area, *photo)},
            {u"read"_s, readText(finding->read)}};
}
