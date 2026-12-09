#pragma once

#include <QList>
#include <QString>
#include <expected>

#include "failure.h"
#include "papercopies.h"
#include "scandecision.h"
#include "scans.h"

class Library;

// What a scan into a spot does with the copies the library has (#399): they
// are told to the rules (ScanDecision) as they stand, and a copy the rules say
// a reading was is brought up to what was seen of it. The scan (ScanPipeline)
// and a finding settled by the person (ScanSettling) do it the same way.
namespace ScanStanding {

// The library's copies as the rules are told of them: each with its own ISBN
// and the spot it stands in now (SpotTree::standing).
[[nodiscard]] QList<ScanDecision::Standing> copies(const Library &library);

// The spot the photo a finding was seen in shows, by its id; empty for none said.
[[nodiscard]] QString spotOf(const Library &library, const Scans::Finding &finding);

// The copy a reading was, as the rules said (ThisCopy): what the edition read
// says of it fills what it left unsaid, when it completes, and it stands in
// `spot` from now on, when it places. Answers the copy as it is now.
[[nodiscard]] std::expected<PaperCopy, Failure> stand(const Library &library, const ScanDecision::ThisCopy &copy, const QString &spot,
                                                      const CopyDetails &edition);

} // namespace ScanStanding
