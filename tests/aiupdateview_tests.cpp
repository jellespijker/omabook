// Bringing books up to date in the window (#318): offered once, shown in a
// book's details, estimated before anything is sent, and laid out at every
// size, in German and right to left.

#include <QQuickItem>
#include <QQuickStyle>
#include <QtTest>

#include "aiupdatedesk.h"
#include "aiversions.h"
#include "desk.h"
#include "graphbuilder.h"

using namespace Qt::StringLiterals;

namespace {

// A book read to its end whose graph is from before the chronology.
[[nodiscard]] qint64 behindBook(Desk &desk) {
    const QString file = desk.dir.filePath(u"The Quay.txt"_s);
    Fixtures::write(file, "Chapter One\n\n" + QByteArray("The tide turned under the quay. ").repeated(40) + "\n");
    Library *library = desk.backend->library();
    const qint64 book = library->add(file).id;
    library->setProgress(book, {.place = {.section = 0, .fraction = 1.0}, .percent = 100, .updated = QDateTime::currentSecsSinceEpoch()});
    Graph(*library).upsert({}, u"event"_s, u"The tide turns"_s, {}, {}, GraphPlace{book, 0, 0.1});
    GraphBuild::setBuiltTo(*library, book, {book, 0, 1.0});
    // None of its chapters' descriptions are missing (#342): its times are what is behind.
    AiVersions::write(*library, book, AiVersions::Feature::Style, {.version = 1, .to = BookPlace{0, 1.0}, .older = {}});
    desk.backend->reload();
    return book;
}

[[nodiscard]] bool sentNothing(Desk &desk, qint64 book) {
    return !AiVersions::of(*desk.backend->library(), book, AiVersions::Feature::Chronology);
}

} // namespace

class AiUpdateViewTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void itIsOfferedOnceAndSendsOnlyOnAYes() {
        Desk desk("en", QByteArray(), false);
        const qint64 book = behindBook(desk);
        QVERIFY(book > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QTRY_VERIFY(desk.shows("aiUpdateOffer"));
        QCOMPARE(desk.settings->aiUpdatesOffered(), AiVersions::signature());
        QVERIFY(sentNothing(desk, book));
        QMetaObject::invokeMethod(desk.find("aiUpdateOfferAccept"), "clicked");
        QTRY_VERIFY(!desk.shows("aiUpdateOffer"));
        QTRY_VERIFY(desk.find("aiUpdateStart")->property("enabled").toBool());
        QVERIFY(desk.find("aiUpdateState")->property("text").toString().contains(u"1 book"_s));
        QVERIFY(sentNothing(desk, book));
        QMetaObject::invokeMethod(desk.find("aiUpdateStart"), "clicked");
        QTRY_VERIFY(desk.find("aiUpdateState")->property("text").toString().contains(u"worked on"_s));
        QVERIFY(!sentNothing(desk, book));
        QTRY_VERIFY(desk.backend->aiUpdates()->behind().isEmpty());
        // Looked at again, it isn't offered a second time.
        desk.backend->aiUpdates()->look();
        QTest::qWait(300);
        QVERIFY(!desk.backend->aiUpdates()->offered());
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void turnedDownItStaysAwayAndTheBookStillSaysSo() {
        Desk desk("en", QByteArray(), false);
        const qint64 book = behindBook(desk);
        desk.settings->setAiUpdatesOffered(u"graph=0"_s); // offered for an older Omabook's versions
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QTRY_VERIFY(desk.shows("aiUpdateOffer"));
        QMetaObject::invokeMethod(desk.find("aiUpdateOfferDecline"), "clicked");
        QTRY_VERIFY(!desk.shows("aiUpdateOffer"));
        QTRY_VERIFY(!desk.backend->aiUpdates()->gains(book).isEmpty());
        QVERIFY(sentNothing(desk, book));
    }

    void atEverySizeInGermanAndRightToLeft() {
        QStringList found;
        for (const QByteArray &language : {QByteArray("en"), QByteArray("de"), QByteArray("ar")}) {
            Desk desk(language, language == "ar" ? lightTheme : QByteArray(), false);
            QVERIFY(behindBook(desk) > 0);
            QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
            if (desk.window->minimumWidth() > 420 || desk.window->minimumHeight() > 360)
                desk.window->setMinimumSize(QSize(420, 360));
            QTRY_VERIFY(desk.shows("aiUpdateOffer"));
            const auto look = [&](const QString &state) {
                desk.settle(1);
                Survey survey{desk.window, desk.touch, {}};
                survey.walk();
                for (const QString &problem : std::as_const(survey.problems))
                    found << u"%1 %2x%3 %4: %5"_s.arg(QString::fromLatin1(language))
                                 .arg(desk.window->width())
                                 .arg(desk.window->height())
                                 .arg(state, problem);
                desk.shot(u"aiupdate-%1-%2-%3x%4"_s.arg(QString::fromLatin1(language), state)
                              .arg(desk.window->width())
                              .arg(desk.window->height()));
            };
            for (const QSize &size : sizes()) {
                QVERIFY(desk.resize(size));
                look(u"offered"_s);
            }
            QMetaObject::invokeMethod(desk.find("aiUpdateOfferAccept"), "clicked");
            QTRY_VERIFY(desk.find("aiUpdateStart")->property("enabled").toBool());
            for (const QSize &size : dialogSizes()) {
                QVERIFY(desk.resize(size));
                look(u"dialog"_s);
            }
            QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
        }
        QVERIFY2(found.isEmpty(), qPrintable(found.mid(0, 30).join(u'\n')));
    }
};

QTEST_MAIN(AiUpdateViewTests)
#include "aiupdateview_tests.moc"
