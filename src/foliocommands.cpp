#include "foliocommands.h"

#include <cstdio>
#include <tuple>

#include "folio.h"
#include "helprequest.h"

int runFolioCli(const QStringList &arguments) {
    if (!HelpRequest::asked(arguments))
        return Folio::run(arguments);
    std::ignore = fputs(Folio::usage, stdout);
    return 0;
}
