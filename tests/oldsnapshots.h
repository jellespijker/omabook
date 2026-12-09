#pragma once
// Snapshots of a library long gone, put in a repository by restic itself
// with a time of their own (restic's --time), so a test sees what thinning
// does to the snapshots of a library no longer here (#430, ADR 0025).

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include "restic.h"

namespace OldSnapshots {

// `count` snapshots of `folder` (made, with a file in it) tagged as the library
// `tag` ("library:<key>") was, an hour apart on the day `daysAgo` days before
// today. Whether all were taken.
[[nodiscard]] inline bool take(const ResticRepository &repository, const QString &folder, const QString &tag, int count, int daysAgo) {
    QFile kept(QDir(folder).filePath(QStringLiteral("omabook.db")));
    if (!QDir().mkpath(folder) || !kept.open(QIODevice::WriteOnly) || kept.write("a library long gone") < 0)
        return false;
    kept.close();
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    QStringList password;
    if (repository.passwordFile.isEmpty())
        environment.insert(QStringLiteral("RESTIC_PASSWORD"), QString::fromUtf8(repository.password));
    else
        password = {QStringLiteral("--password-file"), repository.passwordFile};
    const QDate day = QDate::currentDate().addDays(-daysAgo);
    for (int i = 0; i < count; ++i) {
        const QString time = QDateTime(day, QTime(10 + i, 0)).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        QProcess restic;
        restic.setProcessEnvironment(environment);
        restic.start(QStringLiteral("restic"), QStringList{QStringLiteral("--repo"), repository.location} + password
                                                   + QStringList{QStringLiteral("backup"), QStringLiteral("--time"), time,
                                                                 QStringLiteral("--tag"), QStringLiteral("omabook,") + tag, folder});
        if (!restic.waitForFinished(60000) || restic.exitStatus() != QProcess::NormalExit || restic.exitCode() != 0)
            return false;
    }
    return true;
}

} // namespace OldSnapshots
