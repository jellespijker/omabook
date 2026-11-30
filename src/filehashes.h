#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>

#include <chrono>

// The SHA-256 of files, remembered between runs for as long as a file is as it
// was: same place on the disk, same size, and the same times of its last change
// (#355). Every sync names every cover by its content, and reading them all
// again each time took a third of it. Only derived data: the memory is a cache
// outside the library, and losing it costs one reading.
class FileHashes {
public:
    // A file written this recently is read each time: a second write in the
    // same tick of the disk's clock would look like no write at all.
    static constexpr std::chrono::milliseconds settling{2000};

    // Remembered in `file`, which is read now.
    explicit FileHashes(QString file, std::chrono::milliseconds settled = settling);

    // The memory of the files of the library in `root`, in the cache folder.
    [[nodiscard]] static FileHashes ofLibrary(const QString &root);

    // As Library::hashFile, read only when the file changed since it was last
    // read: empty when it can't be read.
    [[nodiscard]] QString of(const QString &path);

    // Writes what of() was asked for since it was made, and nothing else, so
    // files that went away are forgotten. Nothing is written when all of it
    // was remembered already. A cache that can't be written is no failure.
    void save() const;

private:
    // What a file was when it was read. A file's time of change can't be set
    // back from outside, so an unchanged one means unchanged content.
    struct State {
        qint64 size = 0, modified = 0, changed = 0;
        quint64 inode = 0, device = 0;
        bool operator==(const State &) const = default;
    };
    struct Known {
        State state;
        QByteArray hash;
    };

    QString m_file;
    std::chrono::milliseconds m_settled;
    QHash<QString, Known> m_known;
    QHash<QString, Known> m_asked;
    bool m_read = false; // whether anything had to be read anew
};
