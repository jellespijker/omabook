#pragma once

#include <cstdint>
#include <qobjectdefs.h>

// The codes of Failure (failure.h): why something the layers below the front
// ends were asked couldn't be done (ADR 0005). One enum, kept by area so that
// no one file holds them all (#415): each area's codes are in
// failurecode<area>.h, included below in the order they always had, and worded
// in failure<area>.cpp and the five catalogs. Kept apart from Failure so the
// list can grow without the type around it; callers name them Failure::Code.
namespace FailureCodes {
Q_NAMESPACE

enum class Code : std::uint16_t {
    // Words from elsewhere (a plugin, a server, a program), passed on as they were said: {words}.
    Said,
// The areas, in the order their codes always had, which their values follow.
// Each area's last code has no comma: it is here, between two areas, as moc
// reads the end of one included file and the start of the next only with
// something between them.
// clang-format off
#include "failurecodebooks.h"
    ,
#include "failurecodelibrary.h"
    ,
#include "failurecodesound.h"
    ,
#include "failurecodemeaning.h"
    ,
#include "failurecodedevices.h"
    ,
#include "failurecodehub.h"
    ,
#include "failurecodeai.h"
    ,
#include "failurecodesnapshots.h"
    ,
#include "failurecodeplugins.h"
    // clang-format on
};
Q_ENUM_NS(Code)

} // namespace FailureCodes
