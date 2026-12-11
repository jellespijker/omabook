#pragma once

#include <QFuture>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

#include "filepicker.h"

class Library;
class Settings;

// Scans in the window (#400): photos dropped on it, or picked in a file
// dialog, start one; its findings that wait are listed beside their piece of
// the photo, to be corrected or dismissed there; and a paper copy a scan made
// is shown in its photo, where it was seen. Every rule is the scan's own
// (ScanPipeline, ScanSettling, Scans), as the command line and the tools call
// them; this only asks them. Reading the photos and looking up what was read
// wait for their answers, so they run beside the window, on a library of
// their own, and say how it went when they are done.
class ScanDesk : public QObject {
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ScanDesk)
    // Whether photos are being read, or a correction looked up.
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // Goes up whenever a finding may read otherwise, for what shows them.
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    using LibraryOf = std::function<Library *()>;
    // `settings` say which model may read spines (#385): only their file is read, beside the window.
    ScanDesk(LibraryOf library, FilePicker *picker, const Settings *settings, QObject *parent = nullptr);
    ~ScanDesk() override;

    [[nodiscard]] bool busy() const noexcept { return m_working > 0; }
    [[nodiscard]] int revision() const noexcept { return m_revision; }

    // Asks for photos in a file dialog; those picked are scanned, for their
    // barcodes, or with `spines` for the titles on their spines (#385).
    Q_INVOKABLE void pickPhotos(bool spines = false);
    // Of what was dropped on the window, the pictures are scanned, as one
    // scan, and the videos as another, for their spines (#387); the rest is
    // answered, for what else takes what is dropped.
    Q_INVOKABLE QList<QUrl> takePhotos(const QList<QUrl> &urls);
    // Scans these pictures and videos: every one is let in (ScanPhoto), and
    // of a video the frames taken of it (VideoFrames, #387), before the
    // library is touched. With `spines`, a model that sees pictures reads
    // their spines (SpineReader), the one chosen for seeing pictures, which
    // refuses with why where none may.
    Q_INVOKABLE void scan(const QList<QUrl> &urls, bool spines = false);

    // Every finding that waits, of every scan, the first seen first: its
    // "id", its "scan", what was "read" and "why" it waits, in the window's
    // words, the "reason" as a scan keeps it ("unknown", "not_looked_up",
    // "several", "moved": answered with answer()), and its piece of the photo: the photo's "file" (a URL) and the
    // "crop" in its pixels ({x, y, width, height}); "file" is empty while
    // the photo is still to come from another computer.
    Q_INVOKABLE QVariantList waiting() const;
    // What the person typed of a finding that waits: an ISBN, or else a
    // title, `asTyped` to ask no catalog. Looked up beside the window; said
    // with corrected().
    Q_INVOKABLE void correct(qint64 finding, const QString &typed, bool asTyped);
    // The finding is nothing to add. Why not, in the window's words; nothing when it was done.
    Q_INVOKABLE QString dismiss(qint64 finding);
    // The answer to a finding that waits as moved, or a second copy (#399):
    // the copy that stood elsewhere `moved` to the photo's spot, or this is a
    // second copy, added there. What was done, or why not, in the window's words.
    Q_INVOKABLE QString answer(qint64 finding, bool moved);

    // Where a paper copy was seen, when a scan made it: the photo's "file"
    // (a URL, empty while the photo is still to come from another computer),
    // its "width" and "height", the "region" in its pixels ({x, y, width,
    // height}) and what was "read" there. Empty for a copy no scan made.
    Q_INVOKABLE QVariantMap where(qint64 copy) const;

signals:
    void busyChanged();
    void changed();
    // A scan was made of photos (`scan` its number), or none could be:
    // `said` in the window's words; `waits` whether any of its findings wait.
    void scanned(qint64 scan, const QString &said, bool waits);
    // A correction of `finding` was looked up: `said` what became of it, in
    // the window's words; `added` whether it made a paper copy.
    void corrected(qint64 finding, const QString &said, bool added);
    // A book or a paper copy was written: what shows books is to read them again.
    void wrote();

private:
    // Work beside the window started, and done (on the window's thread), having written or not.
    void working();
    void worked(bool written);

    LibraryOf m_library;
    FilePicker *m_picker;
    const Settings *m_settings;
    QList<QFuture<void>> m_work;
    int m_working = 0;
    // Whether the photos being picked are to be read for their spines.
    bool m_spines = false;
    int m_revision = 0;
};
