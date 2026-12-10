#include "referenceworks.h"

#include <QReadWriteLock>
#include <tuple>
#include <utility>

#include "formatprovider.h"

namespace {

struct Registry {
    QReadWriteLock lock;
    QList<std::shared_ptr<Reference::Work>> works;
};

Registry &registry() {
    static Registry kept;
    return kept;
}

} // namespace

void ReferenceWorks::add(std::shared_ptr<Reference::Work> work) {
    remove(work->declaration().id);
    const QWriteLocker locker(&registry().lock);
    registry().works.append(std::move(work));
}

void ReferenceWorks::remove(const QString &id) {
    const QWriteLocker locker(&registry().lock);
    registry().works.removeIf([&id](const auto &work) { return work->declaration().id == id; });
}

QStringList ReferenceWorks::ids() {
    const QReadLocker locker(&registry().lock);
    QStringList ids;
    for (const auto &work : registry().works)
        ids << work->declaration().id;
    return ids;
}

QList<std::shared_ptr<Reference::Work>> ReferenceWorks::all() {
    // The works are the plugins' that add book formats too: asking for those
    // has a command with no window load its plugins, once.
    std::ignore = Formats::providers();
    const QReadLocker locker(&registry().lock);
    QList<std::shared_ptr<Reference::Work>> here;
    for (const auto &work : registry().works)
        if (work->here())
            here << work;
    return here;
}
