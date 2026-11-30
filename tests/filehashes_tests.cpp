// The hashes of files remembered between runs (#355): the same answer as
// reading the file, whatever happened to it since, and the file only read
// again when it changed.

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "filehashes.h"
#include "fixtures.h"
#include "library.h"

using namespace std::chrono_literals;

class FileHashesTests : public QObject {
    Q_OBJECT

private slots:
    void aRememberedHashIsGivenWhileTheFileIsAsItWas() {
        QTemporaryDir dir;
        const QString file = dir.filePath("cover.jpg"), memory = dir.filePath("memory");
        QVERIFY(Fixtures::write(file, "a picture"));
        const QString hash = Library::hashFile(file);
        FileHashes first(memory, 0ms);
        QCOMPARE(first.of(file), hash);
        first.save();
        // What is remembered is what is given: changed in the memory alone, it is that.
        QByteArray kept = read(memory);
        QVERIFY(kept.contains(hash.toLatin1()));
        kept.replace(hash.toLatin1(), QByteArray(hash.size(), '0'));
        QVERIFY(Fixtures::write(memory, kept));
        FileHashes again(memory, 0ms);
        QCOMPARE(again.of(file), QString(hash.size(), u'0'));
    }

    void aFileThatChangedIsReadAgain() {
        QTemporaryDir dir;
        const QString file = dir.filePath("cover.jpg"), memory = dir.filePath("memory");
        QVERIFY(Fixtures::write(file, "a picture"));
        FileHashes first(memory, 0ms);
        QVERIFY(!first.of(file).isEmpty());
        first.save();
        // As long, written over: only its times and content tell.
        QTest::qWait(20ms);
        QVERIFY(Fixtures::write(file, "b picture"));
        FileHashes again(memory, 0ms);
        QCOMPARE(again.of(file), Library::hashFile(file));
    }

    void aFileJustWrittenIsNotRemembered() {
        QTemporaryDir dir;
        const QString file = dir.filePath("cover.jpg"), memory = dir.filePath("memory");
        QVERIFY(Fixtures::write(file, "a picture"));
        FileHashes hashes(memory);
        QCOMPARE(hashes.of(file), Library::hashFile(file));
        hashes.save();
        QVERIFY(!QFile::exists(memory));
    }

    void whatIsNotThereOrNotReadableIsEmptyAndADamagedMemoryIsPassedOver() {
        QTemporaryDir dir;
        const QString file = dir.filePath("cover.jpg"), memory = dir.filePath("memory");
        QVERIFY(Fixtures::write(memory, "not a memory of anything"));
        FileHashes hashes(memory, 0ms);
        QCOMPARE(hashes.of(file), QString());
        QVERIFY(Fixtures::write(file, "a picture"));
        QCOMPARE(hashes.of(file), Library::hashFile(file));
    }

private:
    [[nodiscard]] static QByteArray read(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
};

QTEST_GUILESS_MAIN(FileHashesTests)
#include "filehashes_tests.moc"
