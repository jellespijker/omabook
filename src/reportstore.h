#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <optional>

// What the reports keep, in a folder of their own in the state folder: the
// reports waiting to be sent, the last one that was, the files crashes left,
// this install's random id, and which faults were reported lately.
namespace Reports {

class Store {
public:
    explicit Store(QString folder);
    // ~/.local/state/omabook/reports
    [[nodiscard]] static QString usualFolder();
    [[nodiscard]] QString folder() const { return m_folder; }

    // This install's id: random, made at the first asking, and naming nobody.
    [[nodiscard]] QString installId() const;
    // A new one, unrelated to the old: the runs waiting under the old are thrown away.
    QString resetId() const;

    // Keeps an event to be sent, unless the same fault (`fingerprint`) was kept
    // within the last day, or as many as a day may have were.
    bool keep(const QJsonObject &event, const QString &fingerprint, const QDateTime &now) const;
    // The files of the events waiting, the oldest first.
    [[nodiscard]] QStringList waiting() const;
    [[nodiscard]] static std::optional<QJsonObject> event(const QString &file);
    // `file`'s event was sent as `body`, which is now the last report.
    void sent(const QString &file, const QByteArray &body) const;
    static void drop(const QString &file);
    // Exactly what the last report held; empty before the first.
    [[nodiscard]] QByteArray last() const;

    // Where the process of this id writes if it crashes, and the files there are.
    [[nodiscard]] QString crashFile(qint64 process) const;
    [[nodiscard]] QStringList crashFiles() const;
    [[nodiscard]] static qint64 processOf(const QString &crashFile);

    // Turned off: nothing waiting is ever sent, a run's count neither. The last report stays, to be read.
    void forget() const;
    // Makes the folder, for this person alone.
    bool make() const;

    // How many reports a day may have.
    static constexpr int aDay = 20;

private:
    [[nodiscard]] bool admit(const QString &fingerprint, const QDateTime &now) const;
    QString m_folder;
};

} // namespace Reports
