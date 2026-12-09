#include "synctakescans.h"

#include <QSize>
#include <algorithm>
#include <tuple>

#include "changelogscans.h"
#include "papercopies.h"
#include "scans.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

using Things = QMap<QString, ReducedScan>;

[[nodiscard]] QString said(const ReducedScan &thing, const QString &field) { return thing.fields.value(field).value; }

// The things in the order they were made: by the stamp of what is said once
// of each (`first`), which their computer wrote one after the other, so a
// scan's findings stay in the order they were seen.
[[nodiscard]] QList<Things::const_iterator> inOrder(const Things &things, const QString &first) {
    QList<Things::const_iterator> ordered;
    for (auto thing = things.cbegin(); thing != things.cend(); ++thing)
        ordered << thing;
    std::ranges::sort(ordered, [&first](const Things::const_iterator &one, const Things::const_iterator &other) {
        const SpaceStamp a = one->fields.value(first);
        const SpaceStamp b = other->fields.value(first);
        return std::tie(a.hlc, a.device, one.key()) < std::tie(b.hlc, b.device, other.key());
    });
    return ordered;
}

void takeFinding(const Library &library, const QString &gid, const ReducedScan &finding) {
    const qint64 scan = Spaces::localId(library, QString(ChangeLogScans::scanEntity), said(finding, u"scan"_s));
    if (scan <= 0)
        return;
    const ChangeLogScans::Settled settled = ChangeLogScans::settledOf(said(finding, u"state"_s));
    const QString entity = QString(ChangeLogScans::findingEntity);
    Scans::take(library, Scans::SaidFinding{.id = gid,
                                            .scan = scan,
                                            .photo = said(finding, u"photo"_s).toInt(),
                                            .area = said(finding, u"area"_s),
                                            .kind = said(finding, u"kind"_s),
                                            .read = said(finding, u"read"_s),
                                            .state = settled.state,
                                            .why = settled.why,
                                            .copy = settled.copy.isEmpty() ? 0 : PaperCopies::numberOf(library, settled.copy),
                                            .same = settled.same.isEmpty() ? 0 : Spaces::localId(library, entity, settled.same)});
}

} // namespace

void SyncTakeScans::take(const Library &library, const ReducedState &merged) {
    // One write: what it brings is taken whole.
    const Library::Batch batch(library);
    for (const auto &scan : inOrder(merged.scans, u"started"_s)) {
        QList<Scans::SaidPhoto> photos;
        for (const ChangeLogScans::Photo &photo : ChangeLogScans::photosOf(said(*scan, u"photos"_s)))
            photos << Scans::SaidPhoto{.size = photo.size, .spot = photo.spot};
        Scans::take(library, Scans::SaidScan{.id = scan.key(), .started = said(*scan, u"started"_s).toLongLong(), .photos = photos});
    }
    for (const auto &finding : inOrder(merged.findings, u"scan"_s))
        takeFinding(library, finding.key(), *finding);
}
