#pragma once

#include <QString>
#include <QtTest>

#include "dictation.h"

// Holding the key, a click, a finger or a pen while Omabook listens, for the
// suites that speak to it through the stand-in microphone (src/testaudio.cpp).
namespace Heard {

// Waits until the clip has heard `ms` of sound, not for `ms` by the clock:
// the stand-in hears a step of 20 ms each time its timer fires, and under
// load the timer fires less often, so a clip held 400 ms could hold less than
// the 300 ms Dictation takes for something said, and nothing was said (#461,
// #467). Where nothing comes to listen (the AI Off), for `ms` by the clock.
inline void heard(Dictation &dictation, int ms) {
    if (!QTest::qWaitFor([&] { return dictation.listening(); }, ms))
        return;
    QVERIFY2(QTest::qWaitFor([&] { return dictation.elapsed() >= ms; }, 20000),
             qPrintable(QString("heard %1 ms of %2").arg(dictation.elapsed()).arg(ms)));
}

} // namespace Heard
