#pragma once

#include <QSet>
#include <QString>
#include <QStringList>
#include <QStringView>

// The few words of a language that say how a book is told: who tells it, in
// which tense, and how close it stays to a mind. Word lists are a rough
// measure, good enough over a chapter, and only for the languages Omabook
// speaks; a book in another has no point of view or tense in its profile.
namespace StyleLexicon {

struct Words {
    QSet<QString> first, second, third; // pronouns, by person
    QSet<QString> past, present;        // common verb forms, by tense
    QSet<QString> inner;                // thinking, feeling and perceiving, as told of someone
    QSet<QString> everyday;             // the commonest words, by which the language is told
    bool pastEndsInEd = false;
};

// The languages there are lists for: "de", "en", "es", "fr", "nl".
[[nodiscard]] QStringList languages();
// The lists of one; nullptr for a language without.
[[nodiscard]] const Words *of(QStringView language);

} // namespace StyleLexicon
