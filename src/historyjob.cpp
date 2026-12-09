#include "historyjob.h"

#include <QCoreApplication>
#include <QEventLoopLocker>
#include <QPointer>
#include <QThreadPool>

#include "graphbuilder.h"
#include "historylookup.h"
#include "referencelookup.h"
#include "referenceworks.h"
#include "styledescribe.h"

void HistoryLookup::inBackground(const Library &library, qint64 book, const QList<GraphBuild::Passage> &read,
                                 const AiRegistry::Answerer &factory, QObject *context, const std::function<void()> &done) {
    const auto upTo = GraphBuild::builtTo(library, book);
    // Wikidata, and the reference works of the plugins running here (#442).
    const auto works = ReferenceWorks::all();
    if (!upTo || !ReferenceLookup::due(library, book, *upTo, works))
        return;
    const QString root = library.root();
    const StyleDescribe::Asker waiting = StyleDescribe::waiting(factory);
    const Model model = [waiting](const AiRequest &request, QString *answer, QString *why) {
        const auto got = waiting(request);
        if (got)
            *answer = *got;
        else
            *why = got.error().text();
        return got.has_value();
    };
    const QPointer<QObject> self(context);
    QThreadPool::globalInstance()->start([root, book, upTo = *upTo, read, model, works, self, done] {
        // Closing the window meanwhile leaves the app running until the answers are kept.
        const QEventLoopLocker locker;
        Library own(root);
        if (!own.open())
            return;
        ReferenceLookup::run(own, book, upTo, {.passage = within(read), .model = model, .stop = {}}, works);
        QMetaObject::invokeMethod(qApp, [self, done] {
            if (self)
                done();
        });
    });
}
