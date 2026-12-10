#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <optional>

#include "graph.h"
#include "lookedup.h"

// Which of what is known of a thing a reference work's page placed (#451,
// GLOSSARY "Looked-up fact"): another name it goes by, a "same as" relation,
// a "before" or "after" one. Each is told with the page it came from, so the
// reader can check it, and only where the reader knows the claim: a claim
// past their place says nothing, as the name or the relation itself doesn't.
namespace LookedUpSaid {

// A claim of a page, placed, and the page.
struct Said {
    LookedUp::Claim claim;
    QString work; // the reference work's id
    LookedUp::Page page;
    QString link;
};

// The claims placed of a thing, from its facts, that `told` reaches.
[[nodiscard]] QList<Said> of(const QList<GraphFact> &facts, const GraphKnown &told);
// The one that says the thing goes by `name`.
[[nodiscard]] std::optional<Said> named(const QList<Said> &said, const QString &name);
// The one that placed the thing's `relation` to a thing that goes by one of `other`.
[[nodiscard]] std::optional<Said> related(const QList<Said> &said, const QString &relation, const QStringList &other);

} // namespace LookedUpSaid
