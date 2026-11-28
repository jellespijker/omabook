#include "languagecode.h"

#include <QLocale>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

QString LanguageCode::twoLetter(const QString &written) {
    static const QRegularExpression threeLetters(u"^([A-Za-z]{3})([-_].*)?$"_s);
    const QRegularExpressionMatch match = threeLetters.match(written);
    if (!match.hasMatch())
        return written;
    // Both of ISO 639-2's codes ("ger" and "deu"), and ISO 639-3's.
    const auto language = QLocale::codeToLanguage(match.captured(1).toLower(), QLocale::ISO639Part2 | QLocale::ISO639Part3);
    if (language == QLocale::AnyLanguage || language == QLocale::C)
        return written;
    const QString code = QLocale::languageToCode(language, QLocale::ISO639Part1);
    return code.isEmpty() ? written : code + match.captured(2);
}
