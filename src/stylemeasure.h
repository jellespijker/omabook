#pragma once

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringView>
#include <QtTypes>

// How a text is written, measured from its words alone, on this computer and
// with no AI (#176, ADR 0016). What is counted adds up: the counts of two
// parts of a book are the counts of both together, so a profile up to a
// reader's place is the sum of the parts before it, and an author's the
// sum of their books'. Nothing of the words themselves is kept.
namespace StyleMeasure {

// The version of what is measured and how: raised when the same text would
// come to other numbers, so what was measured before is measured again.
inline constexpr int version = 1;
// The words of one window the variety of the vocabulary is measured over (a
// moving-average type-token ratio, which a longer book doesn't lower).
inline constexpr int window = 100;
// The longest sentence told apart; longer ones are counted as this long.
inline constexpr int longestSentence = 100;

struct Counts {
    qint64 words = 0;
    qint64 sentences = 0;
    qint64 longWords = 0; // of more than six letters
    // How many sentences there are of each length, in words.
    QMap<int, qint64> sentenceLengths;
    qint64 paragraphs = 0;
    qint64 paragraphWords = 0;
    // How many paragraphs there are by length: 0 for 1 to 10 words, 10 for 11 to 20, up to 300.
    QMap<int, qint64> paragraphLengths;
    qint64 dialogueWords = 0;
    // Of the words in paragraphs (paragraphWords), those of paragraphs told as
    // scene: with direct speech, or between two that have it.
    qint64 sceneWords = 0;
    // The type-token ratios of the windows, summed, and how many there were.
    double variety = 0;
    qint64 windows = 0;
    // Outside direct speech: pronouns by person, verbs by tense, words of
    // thinking and feeling, and all words.
    qint64 first = 0, second = 0, third = 0;
    qint64 past = 0, present = 0;
    qint64 inner = 0;
    qint64 narration = 0;
    // The length of each chapter that ends in the part, in words.
    QList<qint64> chapters;

    Counts &operator+=(const Counts &other);
    bool operator==(const Counts &) const = default;
    [[nodiscard]] QJsonObject toJson() const;
    [[nodiscard]] static Counts fromJson(const QJsonObject &object);
};

// The language a book's words are read as: `said` (the book's own, "en-GB")
// when there are word lists for it, empty when it says another; told by its
// commonest words when it says none, or empty when they don't tell.
[[nodiscard]] QString languageOf(QStringView said, QStringView text);

// Measures a book a section at a time.
class Measurer {
public:
    // Of a book in `language` (languageOf). `wrapped` for pages whose lines
    // are cut where they were full, as a PDF's: such a page is one run of
    // text, with no paragraphs to measure.
    Measurer(QString language, bool wrapped);

    // Measures one section; how many words it had.
    qint64 section(QStringView text);
    // A chapter that ends here, for a paged book whose chapters are its caller's to tell.
    void chapter(qint64 words) { m_counts.chapters << words; }
    // What was measured since the last time, and starts anew.
    [[nodiscard]] Counts take();

private:
    // One paragraph's words, counted; how many it has, and how many of them are speech.
    struct Spoken {
        qint64 words = 0, dialogue = 0;
    };
    Spoken paragraph(QStringView text);
    void word(const QString &folded, bool spoken);

    QString m_language;
    bool m_wrapped;
    Counts m_counts;
    QSet<QString> m_window;
    int m_inWindow = 0;
};

// Which characters of a paragraph are direct speech: between quotation marks
// of any of the usual kinds, or, in a paragraph that starts with a dash, every
// other part between its dashes.
[[nodiscard]] QList<bool> speechIn(QStringView paragraph);

// The numbers a profile is told in, of what was counted in a book in
// `language`: see the plugin guide's `library.style`.
[[nodiscard]] QJsonObject metrics(const Counts &counts, const QString &language);

} // namespace StyleMeasure
