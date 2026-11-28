#include "searchfold.h"

#include <QChar>
#include <algorithm>

QString SearchFold::folded(const QString &text) {
    if (std::ranges::all_of(text, [](QChar c) { return c.unicode() < 0x80; }))
        return text.toCaseFolded();
    const QString apart = text.normalized(QString::NormalizationForm_D);
    QString plain;
    plain.reserve(apart.size());
    bool accented = false; // whether the letter before takes accents that are passed over
    for (const QChar c : apart) {
        if (!c.isMark())
            accented = c.script() == QChar::Script_Latin || c.script() == QChar::Script_Greek;
        else if (accented)
            continue;
        plain += c;
    }
    return plain.normalized(QString::NormalizationForm_C).toCaseFolded();
}

bool SearchFold::contains(const QString &text, const QString &word) { return folded(text).contains(folded(word)); }
