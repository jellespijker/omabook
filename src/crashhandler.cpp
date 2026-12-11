#include "crashhandler.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <fcntl.h>
#include <iterator>
#include <link.h>
#include <span>
#include <string_view>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>
#include <unwind.h>

// What runs after the signal uses only what a signal handler may: open, write,
// close, clock_gettime, glibc's _dl_find_object (made for this, and lock-free,
// as is the unwinder that uses it) and memory set aside beforehand.

namespace {

constexpr std::array caught{SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
constexpr std::size_t crumbsKept = 20;
constexpr std::size_t deepest = 96;

// A line made ready while all is well; empty until its length says otherwise.
template <std::size_t Room> struct Line {
    std::array<char, Room> text{};
    std::atomic<std::size_t> length{0};

    void set(std::string_view line) noexcept {
        length.store(0);
        const std::size_t taken = std::min(line.size(), Room);
        std::ranges::copy(line.substr(0, taken), text.begin());
        // A line cut short still ends as one.
        if (taken > 0)
            *std::next(text.begin(), static_cast<std::ptrdiff_t>(taken - 1)) = '\n';
        length.store(taken);
    }
};

struct State {
    Line<1024> path; // ends in a zero byte, not a line's end
    Line<1024> header;
    Line<640> fatal;
    Line<640> exception;
    std::array<Line<400>, crumbsKept> crumbs;
    std::atomic<std::size_t> crumbsSaid{0};
    std::atomic<bool> armed{false};
    // The handler's own stack, for the one thread that installs it, so that a
    // stack that ran out can still be said.
    alignas(16) std::array<char, std::size_t{128} * 1024> stack{};
    std::array<std::uintptr_t, deepest> frames{};
};
// Static and zeroed from the start, so there is nothing to make in a handler.
// A signal handler is given nothing but the signal: what it writes is global.
constinit State state{}; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): read by the signal handler

void put(int file, std::string_view text) noexcept {
    while (!text.empty()) {
        const ssize_t written = ::write(file, text.data(), text.size());
        if (written > 0)
            text.remove_prefix(static_cast<std::size_t>(written));
        else if (written == 0 || errno != EINTR)
            return; // nothing better to do while crashing
    }
}

template <std::size_t Room> void put(int file, const Line<Room> &line) noexcept {
    put(file, std::string_view(line.text.begin(), line.length.load()));
}

void putNumber(int file, std::uint64_t value, unsigned base = 10) noexcept {
    constexpr std::string_view digit = "0123456789abcdef";
    std::array<char, 24> digits{};
    const std::span written(digits);
    std::size_t at = written.size();
    for (bool more = true; more; more = value != 0) {
        written[--at] = digit[value % base];
        value /= base;
    }
    const std::span<const char> result = written.subspan(at);
    put(file, std::string_view(result.begin(), result.end()));
}

// `bytes` in hex, two digits each.
void putHex(int file, std::span<const unsigned char> bytes) noexcept {
    for (const unsigned char byte : bytes) {
        if (byte < 16)
            put(file, "0");
        putNumber(file, byte, 16);
    }
}

// What lies at `address`, as the structure it is: the loader mapped it there.
template <typename Mapped> [[nodiscard]] Mapped mappedAt(std::uintptr_t address) noexcept {
    Mapped held{};
    std::memcpy(&held, std::bit_cast<const void *>(address), sizeof(Mapped));
    return held;
}

// The memory a loaded part was mapped to.
struct Range {
    std::uintptr_t start = 0;
    std::uintptr_t end = 0;

    [[nodiscard]] bool holds(std::uintptr_t from, std::size_t size) const noexcept {
        return from >= start && from <= end && size <= end - from;
    }
};

struct BuildId {
    std::array<unsigned char, 32> bytes{};
    std::size_t length = 0;
};

// The build id among the notes from `at` to `stop`, none of length 0.
[[nodiscard]] BuildId idInNotes(const Range &part, std::uintptr_t at, std::uintptr_t stop) noexcept {
    constexpr std::array gnu{'G', 'N', 'U', '\0'};
    while (part.holds(at, sizeof(ElfW(Nhdr))) && at + sizeof(ElfW(Nhdr)) <= stop) {
        const auto note = mappedAt<ElfW(Nhdr)>(at);
        const std::uintptr_t name = at + sizeof(ElfW(Nhdr));
        const std::uintptr_t value = name + ((note.n_namesz + 3U) & ~3U);
        if (!part.holds(name, note.n_namesz) || !part.holds(value, note.n_descsz))
            break;
        if (note.n_type == NT_GNU_BUILD_ID && note.n_namesz == gnu.size() && mappedAt<std::array<char, 4>>(name) == gnu) {
            BuildId id;
            id.length = std::min<std::size_t>(note.n_descsz, id.bytes.size());
            std::memcpy(id.bytes.data(), std::bit_cast<const void *>(value), id.length);
            return id;
        }
        at = value + ((note.n_descsz + 3U) & ~3U);
    }
    return {};
}

// The build id the linker gave a loaded part, read from its own headers in
// memory, each looked at only where it lies inside the part.
[[nodiscard]] BuildId buildIdOf(const dl_find_object &found) noexcept {
    const Range part{.start = std::bit_cast<std::uintptr_t>(found.dlfo_map_start),
                     .end = std::bit_cast<std::uintptr_t>(found.dlfo_map_end)};
    if (!part.holds(part.start, sizeof(ElfW(Ehdr))))
        return {};
    const auto header = mappedAt<ElfW(Ehdr)>(part.start);
    if (std::memcmp(&header.e_ident, ELFMAG, SELFMAG) != 0)
        return {};
    for (std::size_t i = 0; i < header.e_phnum; ++i) {
        const std::uintptr_t at = part.start + header.e_phoff + (i * sizeof(ElfW(Phdr)));
        if (!part.holds(at, sizeof(ElfW(Phdr))))
            break;
        const auto program = mappedAt<ElfW(Phdr)>(at);
        if (program.p_type != PT_NOTE)
            continue;
        const std::uintptr_t notes = found.dlfo_link_map->l_addr + program.p_vaddr;
        if (const BuildId id = idInNotes(part, notes, notes + program.p_memsz); id.length > 0)
            return id;
    }
    return {};
}

// In hex, two digits a byte; "-" where there is none.
void putBuildId(int file, const BuildId &id) noexcept {
    if (id.length == 0)
        put(file, "-");
    for (const unsigned char byte : std::span(id.bytes).first(id.length)) {
        if (byte < 16)
            put(file, "0");
        putNumber(file, byte, 16);
    }
}

// A part's file name where it can name nobody: the program's own and the system's.
[[nodiscard]] std::string_view partName(const dl_find_object &found) noexcept {
    const std::string_view path = found.dlfo_link_map->l_name ? found.dlfo_link_map->l_name : "";
    if (path.empty())
        return "omabook"; // the program itself
    if (!path.starts_with("/usr/") && !path.starts_with("/lib") && !path.starts_with("linux-"))
        return "-";
    const std::size_t slash = path.rfind('/');
    const std::string_view name = slash == std::string_view::npos ? path : path.substr(slash + 1);
    return name.contains(' ') ? "-" : name;
}

void putFrame(int file, std::uintptr_t address) noexcept {
    put(file, "frame ");
    putNumber(file, address, 16);
    dl_find_object found{};
    // The address as the pointer glibc looks it up by.
    if (_dl_find_object(std::bit_cast<void *>(address), &found) != 0) {
        put(file, " 0 0 - -\n");
        return;
    }
    put(file, " ");
    putNumber(file, std::bit_cast<std::uintptr_t>(found.dlfo_map_start), 16);
    put(file, " ");
    putNumber(file, std::bit_cast<std::uintptr_t>(found.dlfo_map_end), 16);
    put(file, " ");
    putBuildId(file, buildIdOf(found));
    put(file, " ");
    put(file, partName(found));
    put(file, "\n");
}

struct Walk {
    std::size_t count = 0;
};

_Unwind_Reason_Code takeFrame(_Unwind_Context *context, void *data) noexcept {
    auto &walk = *static_cast<Walk *>(data);
    const std::uintptr_t address = _Unwind_GetIP(context);
    if (address == 0 || walk.count >= state.frames.size())
        return _URC_END_OF_STACK;
    std::span(state.frames)[walk.count++] = address;
    return _URC_NO_REASON;
}

// Where the signal struck; 0 where this processor's register isn't known.
[[nodiscard]] std::uintptr_t struckAt(const void *context) noexcept {
    const auto *machine = static_cast<const ucontext_t *>(context);
#ifdef __x86_64__
    return static_cast<std::uintptr_t>(machine->uc_mcontext.gregs[REG_RIP]);
#elifdef __aarch64__
    return static_cast<std::uintptr_t>(machine->uc_mcontext.pc);
#else
    return 0;
#endif
}

void putStack(int file, const void *context) noexcept {
    Walk walk;
    _Unwind_Backtrace(takeFrame, &walk);
    const auto all = std::span(state.frames).first(walk.count);
    // From where it struck: what is above that is this handler's own.
    const auto struck = std::ranges::find(all, struckAt(context));
    for (auto frame = struck == all.end() ? all.begin() : struck; frame != all.end(); ++frame)
        putFrame(file, *frame);
}

// Whether another process sent the signal (kill, sigqueue), rather than a fault
// of this one or its own raise() or abort().
[[nodiscard]] bool sentFromElsewhere(const siginfo_t *info) noexcept {
    return info != nullptr && info->si_code <= 0 && info->si_pid != ::getpid();
}

void putReport(int signal, const siginfo_t *info, const void *context) noexcept {
    // Never through a link, and for this person alone.
    const int file = ::open(state.path.text.begin(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (file < 0)
        return;
    put(file, state.header);
    timespec now{};
    ::clock_gettime(CLOCK_REALTIME, &now);
    put(file, "time ");
    putNumber(file, static_cast<std::uint64_t>(now.tv_sec));
    put(file, "\nsignal ");
    putNumber(file, static_cast<std::uint64_t>(signal));
    put(file, "\n");
    if (sentFromElsewhere(info))
        put(file, "sent\n");
    put(file, state.exception);
    put(file, state.fatal);
    const std::size_t said = state.crumbsSaid.load();
    for (std::size_t at = said > crumbsKept ? said - crumbsKept : 0; at < said; ++at)
        put(file, std::span(state.crumbs)[at % crumbsKept]);
    putStack(file, context);
    put(file, "end\n");
    ::close(file);
}

// The shape sigaction() gives a handler, whose pointers it can't take as const.
// NOLINTNEXTLINE(misc-const-correctness): the signature sigaction() sets
extern "C" void onCrash(int signal, siginfo_t *info, void *context) {
    const int kept = errno;
    if (state.armed.exchange(false))
        putReport(signal, info, context);
    errno = kept;
    // The handler is gone already (SA_RESETHAND). A fault happens again when
    // this returns, and ends the process with its core as before; a signal
    // that was sent (abort(), kill) is sent again.
    if (info == nullptr || info->si_code <= 0)
        ::syscall(SYS_tgkill, ::getpid(), ::syscall(SYS_gettid), signal);
}

// Whether `signal` is handled by default, or by this handler.
[[nodiscard]] bool unhandled(int signal) noexcept {
    struct sigaction now{};
    if (::sigaction(signal, nullptr, &now) != 0)
        return false;
    if ((static_cast<unsigned>(now.sa_flags) & static_cast<unsigned>(SA_SIGINFO)) != 0)
        return now.sa_sigaction == &onCrash;
    return now.sa_handler == SIG_DFL;
}

void giveStack() noexcept {
    stack_t now{};
    if (::sigaltstack(nullptr, &now) != 0 || (static_cast<unsigned>(now.ss_flags) & static_cast<unsigned>(SS_DISABLE)) == 0)
        return; // someone else's is left as it is
    const stack_t own{.ss_sp = state.stack.data(), .ss_flags = 0, .ss_size = state.stack.size()};
    ::sigaltstack(&own, nullptr);
}

} // namespace

bool CrashHandler::available() noexcept {
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
    return false;
#else
    return true;
#endif
}

bool CrashHandler::install(const QByteArray &path, const QByteArray &header) {
    if (!available() || path.isEmpty() || path.size() >= static_cast<qsizetype>(state.path.text.size())
        || !std::ranges::all_of(caught, unhandled))
        return false;
    // The path whole, with the zero byte that ends it.
    std::ranges::fill(state.path.text, '\0');
    std::copy_n(path.constData(), path.size(), state.path.text.begin());
    state.header.set({header.constData(), static_cast<std::size_t>(header.size())});
    giveStack();
    struct sigaction action{};
    action.sa_sigaction = &onCrash;
    action.sa_flags = static_cast<int>(static_cast<unsigned>(SA_SIGINFO) | static_cast<unsigned>(SA_ONSTACK) | SA_RESETHAND);
    sigemptyset(&action.sa_mask);
    state.armed.store(true);
    for (const int signal : caught)
        ::sigaction(signal, &action, nullptr);
    return true;
}

void CrashHandler::uninstall() noexcept {
    if (!state.armed.exchange(false))
        return;
    struct sigaction action{};
    action.sa_handler = SIG_DFL;
    sigemptyset(&action.sa_mask);
    for (const int signal : caught)
        if (unhandled(signal))
            ::sigaction(signal, &action, nullptr);
    state.fatal.length.store(0);
    state.exception.length.store(0);
    state.crumbsSaid.store(0);
}

bool CrashHandler::installed() noexcept { return state.armed.load(); }

void CrashHandler::note(Note kind, const QByteArray &line) noexcept {
    auto &to = kind == Note::Fatal ? state.fatal : state.exception;
    to.set({line.constData(), static_cast<std::size_t>(line.size())});
}

CrashHandler::Part CrashHandler::partHolding(quint64 address) {
    dl_find_object found{};
    if (_dl_find_object(std::bit_cast<void *>(static_cast<std::uintptr_t>(address)), &found) != 0)
        return {};
    const BuildId id = buildIdOf(found);
    QByteArray bytes(static_cast<qsizetype>(id.length), '\0');
    std::memcpy(bytes.data(), id.bytes.data(), id.length);
    return {.start = std::bit_cast<std::uintptr_t>(found.dlfo_map_start), .buildId = bytes.toHex()};
}

void CrashHandler::addCrumb(const QByteArray &line) noexcept {
    const std::size_t at = state.crumbsSaid.load();
    std::span(state.crumbs)[at % crumbsKept].set({line.constData(), static_cast<std::size_t>(line.size())});
    state.crumbsSaid.store(at + 1);
}
