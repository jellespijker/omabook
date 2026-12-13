#pragma once

#include <array>
#include <span>

#include "failure.h"

// The sentences of Failure's codes, for failure.cpp and the tables of the
// areas: how one is marked, and where each area's are (#415).
namespace FailureWords {

// Marks a sentence for the catalogs (bin/i18n reads what tr() is handed) and
// gives it back as it is; Failure::text() translates it when it is shown. A
// counted one is marked tr("...", "", counted), and its %n is the failure's count.
constexpr auto tr = [](const char *text, const char * = nullptr, bool = false) { return text; };
constexpr bool counted = true;

struct Wording {
    Failure::Code code;
    const char *text;
};

// Each area's, in failure<area>.cpp beside its codes in failurecode<area>.h,
// so that no one file holds them all.
[[nodiscard]] std::span<const Wording> books();
[[nodiscard]] std::span<const Wording> library();
[[nodiscard]] std::span<const Wording> sound();
[[nodiscard]] std::span<const Wording> meaning();
[[nodiscard]] std::span<const Wording> devices();
[[nodiscard]] std::span<const Wording> hub();
[[nodiscard]] std::span<const Wording> ai();
[[nodiscard]] std::span<const Wording> snapshots();
[[nodiscard]] std::span<const Wording> plugins();

// Every area's, to find a code's sentence in.
[[nodiscard]] inline std::array<std::span<const Wording>, 9> tables() {
    return {books(), library(), sound(), meaning(), devices(), hub(), ai(), snapshots(), plugins()};
}

} // namespace FailureWords
