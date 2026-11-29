#include "helprequest.h"

#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

bool HelpRequest::asked(const QStringList &given) {
    if (given.size() <= 1 || given.at(1) == "help"_L1)
        return true;
    static constexpr std::array words{"--help"_L1, "--help-all"_L1, "-h"_L1, "--version"_L1, "-v"_L1};
    const qsizetype end = given.indexOf(u"--"_s, 1);
    return std::ranges::any_of(end < 0 ? given.mid(1) : given.mid(1, end - 1), [](const QString &argument) {
        return std::ranges::any_of(words, [&argument](QLatin1StringView word) { return argument == word; });
    });
}
