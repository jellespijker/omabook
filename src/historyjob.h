#pragma once

#include <QList>
#include <QObject>
#include <QtTypes>
#include <functional>

#include "airegistry.h"
#include "graphpassages.h"
#include "library.h"

// The window's lookup of real events (#321, historylookup.h) once the graph of
// a book grew: on a thread of its own, with a library of its own there, so
// that neither the network nor the model holds the window up.
namespace HistoryLookup {

// Looks up what of `book` waits, as far as its graph is built, if anything
// does; `read` is the text just sent, for a model to tell namesakes apart.
// `done` is called on the caller's thread once it is over, unless `context`
// is gone by then.
void inBackground(const Library &library, qint64 book, const QList<GraphBuild::Passage> &read, const AiRegistry::Answerer &factory,
                  QObject *context, const std::function<void()> &done);

} // namespace HistoryLookup
