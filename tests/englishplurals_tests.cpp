// The English of a counted string reads right for one (#410): "The rule finds
// 1 book.", never "1 books".

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QtTest>

#include "translator.h"

class EnglishPluralsTests : public QObject {
    Q_OBJECT

private slots:
    void theRuleCountSaysOneBook() {
        QCOMPARE(Translator::english("The rule finds %Ln books.", 1), QString("The rule finds %Ln book."));
        QCOMPARE(Translator::english("The rule finds %Ln books.", 8), QString("The rule finds %Ln books."));
    }

    void noOneFormCountsAPluralNoun() {
        QFile file(QFINDTESTDATA("../src/i18n/en.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject english = QJsonDocument::fromJson(file.readAll()).object();
        // The word after the count is the plural one ("books", not "glass") and
        // the one form kept it unchanged from the other form.
        static const QRegularExpression counted(R"(%L?n (\w+))");
        QStringList problems;
        for (auto it = english.begin(); it != english.end(); ++it) {
            const QJsonObject forms = it.value().toObject();
            const QString one = counted.match(forms.value("one").toString()).captured(1);
            const QString other = counted.match(forms.value("other").toString()).captured(1);
            if (!one.isEmpty() && one == other && one.endsWith('s') && !one.endsWith("ss"))
                problems << it.key();
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }
};

QTEST_GUILESS_MAIN(EnglishPluralsTests)
#include "englishplurals_tests.moc"
