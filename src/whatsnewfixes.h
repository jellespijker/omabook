#pragma once

#include <QList>

#include "manual.h"

// What's new in the releases that are mostly fixes, in the order they came out.
[[nodiscard]] QList<Manual::Step> fixReleases();

// And in those after the 0.7.0 release, which follow its entries.
[[nodiscard]] QList<Manual::Step> laterFixReleases();
