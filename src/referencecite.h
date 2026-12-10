#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QtTypes>
#include <optional>

#include "document.h"
#include "graph.h"
#include "library.h"
#include "lookedup.h"

// Where a reference work's citation points in the library (#442, ADR 0026):
// a work's title matched against the books that share a tenant with the one
// looked up in, and a chapter's label against that book's contents
// ("Chapter 3", "3", "Prologue", "Interlude I-3", "Ars Arcanum"). What isn't
// matched surely, to one book and one section, has no place, and the claim
// isn't taken.
class ReferenceCite {
public:
    // Citations of the things met in `book`.
    ReferenceCite(const Library &library, qint64 book);

    // The place a claim is revealed at: the end of the section it cites,
    // so that nothing of the chapter is told before the reader has read it.
    [[nodiscard]] std::optional<GraphPlace> place(const LookedUp::Claim &claim);

    // The one section of these contents a chapter's label names.
    [[nodiscard]] static std::optional<int> section(const QList<TocEntry> &contents, const QString &label);

private:
    [[nodiscard]] std::optional<qint64> bookTitled(const QString &title) const;
    [[nodiscard]] const QList<TocEntry> &contentsOf(qint64 book);

    const Library &m_library; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): lives for one lookup
    qint64 m_book;
    QHash<qint64, QList<TocEntry>> m_contents; // opened once each
};
