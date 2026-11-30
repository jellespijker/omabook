// What the program gives back of the memory it frees: a large block goes to
// the system with its freeing, also after larger ones came and went (#358).

#include <QByteArray>
#include <QtTest>

#ifdef __GLIBC__
#include <malloc.h>
#endif

#include "freedmemory.h"

namespace {

[[nodiscard]] constexpr bool sanitized() noexcept {
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
    return true;
#else
    return false;
#endif
}

} // namespace

class FreedMemoryTests : public QObject {
    Q_OBJECT

private slots:
    void aLargeBlockStaysOutsideTheArenasAfterALargerOneWasFreed() {
#ifdef __GLIBC__
        if (sanitized())
            QSKIP("a sanitizer allocates instead of glibc");
        qunsetenv("MALLOC_MMAP_THRESHOLD_");
        qunsetenv("GLIBC_TUNABLES");
        FreedMemory::returnLargeBlocks();
        // What would raise glibc's own threshold above the next block.
        QByteArray larger(8 << 20, 'a');
        QCOMPARE(larger.count('a'), larger.size());
        larger = QByteArray();
        const std::size_t before = mallinfo2().hblkhd;
        const QByteArray block(1 << 20, 'b');
        QCOMPARE(block.count('b'), block.size());
        QVERIFY2(mallinfo2().hblkhd >= before + (1U << 20), "the block was taken from an arena");
#else
        QSKIP("glibc's own");
#endif
    }
};

QTEST_GUILESS_MAIN(FreedMemoryTests)
#include "freedmemory_tests.moc"
