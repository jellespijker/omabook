#pragma once

#include <QString>
#include <QtTypes>

#include <optional>

// Which books of each library the script plugins have been told of: the
// highest number among them, kept beside the plugins, so a book added while
// Omabook wasn't running is still announced to them.
class ScriptSeen {
public:
    explicit ScriptSeen(const QString &pluginsFolder);

    // The highest number told of in `library`; none for one not looked at yet.
    [[nodiscard]] std::optional<qint64> upTo(const QString &library) const;
    // Remembers it. Written only where there is a plugins folder; one that
    // can't be written tells of the same books again next time.
    void record(const QString &library, qint64 highest) const;

private:
    QString m_folder;
};
