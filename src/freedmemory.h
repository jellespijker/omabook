#pragma once

// What a window left open keeps of memory it has freed (#349).
//
// glibc gives each thread that allocates an arena of its own, up to eight per
// core, and keeps what is freed in one: a job that holds some hundreds of MB
// for a moment, as a sync of a large library does, leaves that much behind on
// every pool thread it ever ran on, gigabytes in a day.
namespace FreedMemory {

// Bounds the arenas the program's threads share to one a core, and eight at
// least, before it starts any thread; as the environment says instead, when it
// says (MALLOC_ARENA_MAX, GLIBC_TUNABLES). No fewer: threads that allocate at
// once and share an arena wait for each other, several times as long.
void boundArenas() noexcept;

// Gives what is free in every arena back to the system.
void giveBack() noexcept;

// Gives it back at the end of the scope it is declared in: first in a heavy
// background job, so that all the job held is freed by then.
struct AfterJob {
    AfterJob() = default;
    ~AfterJob() { giveBack(); }
    AfterJob(const AfterJob &) = delete;
    AfterJob &operator=(const AfterJob &) = delete;
    AfterJob(AfterJob &&) = delete;
    AfterJob &operator=(AfterJob &&) = delete;
};

} // namespace FreedMemory
