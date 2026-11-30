#include "freedmemory.h"

#include <QtEnvironmentVariables>
#include <algorithm>
#include <thread>
#ifdef __GLIBC__
#include <malloc.h>
#include <tuple>
#endif

void FreedMemory::boundArenas() noexcept {
#ifdef __GLIBC__
    constexpr unsigned atLeast = 8;
    const auto arenas = static_cast<int>(std::max(atLeast, std::thread::hardware_concurrency()));
    if (!qEnvironmentVariableIsSet("MALLOC_ARENA_MAX") && !qEnvironmentVariableIsSet("GLIBC_TUNABLES"))
        // Refused, the arenas stay as they were.
        std::ignore = mallopt(M_ARENA_MAX, arenas); // NOLINT(concurrency-mt-unsafe): called before there is a second thread
#endif
}

void FreedMemory::returnLargeBlocks() noexcept {
#ifdef __GLIBC__
    constexpr int large = 128 * 1024; // glibc's own, before it raises it
    if (!qEnvironmentVariableIsSet("MALLOC_MMAP_THRESHOLD_") && !qEnvironmentVariableIsSet("GLIBC_TUNABLES"))
        // Refused, the threshold goes on moving as it did.
        std::ignore = mallopt(M_MMAP_THRESHOLD, large); // NOLINT(concurrency-mt-unsafe): called before there is a second thread
#endif
}

void FreedMemory::giveBack() noexcept {
#ifdef __GLIBC__
    std::ignore = malloc_trim(0); // whether there was anything to give is no matter
#endif
}
