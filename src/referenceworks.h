#pragma once

#include <QList>
#include <QString>
#include <memory>

#include "referencework.h"

// The reference works a program has (#442): those of the plugins it runs,
// which the plugins' set adds and takes away as they load and go
// (ScriptPlugins::syncFormats), the way it does their book formats. A
// command with no window has its plugins loaded the first time it asks.
// Safe to use from any thread.
namespace ReferenceWorks {

void add(std::shared_ptr<Reference::Work> work);
void remove(const QString &id);
// The ids of those added.
[[nodiscard]] QStringList ids();
// Those that can be asked now.
[[nodiscard]] QList<std::shared_ptr<Reference::Work>> all();

} // namespace ReferenceWorks
