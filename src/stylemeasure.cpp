#include "stylemeasure.h"

#include <QHash>
#include <QJsonArray>
#include <QTextBoundaryFinder>
#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <utility>
#include <vector>

#include "stylelexicon.h"

using namespace Qt::StringLiterals;

namespace {

constexpr int paragraphStep = 10, longestParagraph = 300;
// The least that says a person or a tense, and the least share that decides one.
constexpr qint64 leastMarks = 5;
constexpr double firstShare = 0.35, tenseShare = 0.65;
// Words of thinking and feeling per thousand of narration from which a third person is close.
constexpr double closeFrom = 5.0;

// A word of a text: where it starts, and what it says.
struct Word {
    qsizetype start = 0;
    QStringView text;
};

[[nodiscard]] std::vector<Word> wordsOf(QStringView text) {
    std::vector<Word> words;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Word, text.data(), text.size());
    qsizetype start = 0;
    for (qsizetype end = finder.toNextBoundary(); end >= 0; end = finder.toNextBoundary()) {
        const QStringView piece = text.sliced(start, end - start);
        if (std::ranges::any_of(piece, [](QChar c) { return c.isLetterOrNumber(); }))
            words.push_back({start, piece});
        start = end;
    }
    return words;
}

[[nodiscard]] bool isApostrophe(QChar c) { return c == u'\'' || c == QChar(0x2019); }

// The word a list is asked for: without what an apostrophe joins to it, "i'm"
// as "i" and the French "j'ai" as "j" and "ai".
[[nodiscard]] QStringList partsOf(const QString &word, const QString &language) {
    const auto *const cut = std::ranges::find_if(word, isApostrophe);
    if (cut == word.end())
        return {word};
    const qsizetype at = cut - word.begin();
    if (language == "fr"_L1)
        return {word.left(at), word.mid(at + 1)};
    return {word.left(at)};
}

[[nodiscard]] bool isDash(QChar c) { return c == QChar(0x2014) || c == QChar(0x2013) || c == QChar(0x2015); }

// What closes a quotation opened by `c`, as any of these; empty when it opens none.
[[nodiscard]] QStringView closersOf(QChar c) {
    switch (c.unicode()) {
    case u'"':
        return u"\"";
    case 0x201C: // “
        return u"”";
    case 0x201E: // „
        return u"“”";
    case 0x00AB: // «
        return u"»";
    case 0x00BB: // »
        return u"«";
    case 0x300C: // 「
        return u"」";
    case 0x300E: // 『
        return u"』";
    case 0x2018: // ‘
        return u"’";
    default:
        return {};
    }
}

// Whether the mark at `at` closes: a ’ before a letter is an apostrophe.
[[nodiscard]] bool closes(QStringView text, qsizetype at, QStringView closers) {
    if (!closers.contains(text[at]))
        return false;
    return text[at] != QChar(0x2019) || at + 1 >= text.size() || !text[at + 1].isLetter();
}

void mapInto(QJsonObject &into, QLatin1StringView key, const QMap<int, qint64> &map) {
    if (map.isEmpty())
        return;
    QJsonArray pairs;
    for (auto entry = map.cbegin(); entry != map.cend(); ++entry)
        pairs << QJsonArray{entry.key(), entry.value()};
    into.insert(key, pairs);
}

[[nodiscard]] QMap<int, qint64> mapFrom(const QJsonValue &value) {
    QMap<int, qint64> map;
    for (const auto &pair : value.toArray())
        map[pair.toArray().at(0).toInt()] += pair.toArray().at(1).toInteger();
    return map;
}

// The numbers that are one count each, by the name they are kept under.
struct Named {
    QLatin1StringView name;
    qint64 StyleMeasure::Counts::*count = nullptr;
};
using StyleMeasure::Counts;
constexpr std::array named{Named{"words"_L1, &Counts::words},
                           Named{"sentences"_L1, &Counts::sentences},
                           Named{"long"_L1, &Counts::longWords},
                           Named{"paragraphs"_L1, &Counts::paragraphs},
                           Named{"paragraph_words"_L1, &Counts::paragraphWords},
                           Named{"dialogue"_L1, &Counts::dialogueWords},
                           Named{"scene"_L1, &Counts::sceneWords},
                           Named{"windows"_L1, &Counts::windows},
                           Named{"first"_L1, &Counts::first},
                           Named{"second"_L1, &Counts::second},
                           Named{"third"_L1, &Counts::third},
                           Named{"past"_L1, &Counts::past},
                           Named{"present"_L1, &Counts::present},
                           Named{"inner"_L1, &Counts::inner},
                           Named{"narration"_L1, &Counts::narration}};

[[nodiscard]] double rounded(double value, int places = 1) {
    const double scale = std::pow(10.0, places);
    return std::round(value * scale) / scale;
}

[[nodiscard]] double share(qint64 part, qint64 whole) {
    return whole > 0 ? rounded(static_cast<double>(part) / static_cast<double>(whole), 3) : 0.0;
}

// How many fall in each range of lengths, from the counts by length.
[[nodiscard]] QJsonArray histogram(const QMap<int, qint64> &lengths, std::span<const int> from, int offset) {
    QJsonArray bars;
    for (size_t bar = 0; bar < from.size(); ++bar) {
        const bool last = bar + 1 == from.size();
        qint64 count = 0;
        for (auto length = lengths.cbegin(); length != lengths.cend(); ++length)
            if (length.key() + offset >= from[bar] && (last || length.key() + offset < from[bar + 1]))
                count += length.value();
        QJsonObject entry{{"from", from[bar]}, {"count", count}};
        if (!last)
            entry.insert("to", from[bar + 1] - 1);
        bars << entry;
    }
    return bars;
}

// The length half of them (or this share) don't pass.
[[nodiscard]] int lengthAt(const QMap<int, qint64> &lengths, qint64 total, double part) {
    const double wanted = part * static_cast<double>(total);
    qint64 seen = 0;
    for (auto length = lengths.cbegin(); length != lengths.cend(); ++length) {
        seen += length.value();
        if (static_cast<double>(seen) >= wanted)
            return length.key();
    }
    return 0;
}

[[nodiscard]] QString pointOfView(const Counts &counts) {
    const qint64 persons = counts.first + counts.second + counts.third;
    if (persons < leastMarks)
        return {};
    if (static_cast<double>(counts.first) >= firstShare * static_cast<double>(persons))
        return u"first"_s;
    if (counts.second > counts.third && counts.second > counts.first)
        return u"second"_s;
    const double inner = counts.narration > 0 ? 1000.0 * static_cast<double>(counts.inner) / static_cast<double>(counts.narration) : 0.0;
    return inner >= closeFrom ? u"third-close"_s : u"third-distant"_s;
}

[[nodiscard]] QString tense(const Counts &counts) {
    const qint64 verbs = counts.past + counts.present;
    if (verbs < leastMarks)
        return {};
    const double past = static_cast<double>(counts.past) / static_cast<double>(verbs);
    if (past >= tenseShare)
        return u"past"_s;
    return past <= 1 - tenseShare ? u"present"_s : u"mixed"_s;
}

// LIX (Björnsson): words a sentence plus the share of long words, which
// reads alike across the European languages.
[[nodiscard]] QJsonObject readingLevel(const Counts &counts) {
    const double lix = static_cast<double>(counts.words) / static_cast<double>(counts.sentences)
                       + 100.0 * static_cast<double>(counts.longWords) / static_cast<double>(counts.words);
    // Björnsson's bands, each up to its bound; past the last it is very hard.
    static constexpr std::array bands{std::pair{30, "very-easy"_L1}, std::pair{40, "easy"_L1}, std::pair{50, "medium"_L1},
                                      std::pair{60, "hard"_L1}};
    const auto *const below = std::ranges::find_if(bands, [lix](const auto &band) { return lix < band.first; });
    return {{"lix", rounded(lix)}, {"band", below == bands.end() ? u"very-hard"_s : QString(below->second)}};
}

} // namespace

StyleMeasure::Counts &StyleMeasure::Counts::operator+=(const Counts &other) {
    for (const Named &one : named)
        this->*one.count += other.*one.count;
    for (auto length = other.sentenceLengths.cbegin(); length != other.sentenceLengths.cend(); ++length)
        sentenceLengths[length.key()] += length.value();
    for (auto length = other.paragraphLengths.cbegin(); length != other.paragraphLengths.cend(); ++length)
        paragraphLengths[length.key()] += length.value();
    variety += other.variety;
    chapters += other.chapters;
    return *this;
}

QJsonObject StyleMeasure::Counts::toJson() const {
    QJsonObject object;
    for (const Named &one : named)
        if (this->*one.count != 0)
            object.insert(one.name, this->*one.count);
    mapInto(object, "sentence_lengths"_L1, sentenceLengths);
    mapInto(object, "paragraph_lengths"_L1, paragraphLengths);
    if (windows > 0)
        object.insert("variety", rounded(variety, 4));
    if (!chapters.isEmpty()) {
        QJsonArray lengths;
        for (const qint64 chapterWords : chapters)
            lengths << chapterWords;
        object.insert("chapters", lengths);
    }
    return object;
}

StyleMeasure::Counts StyleMeasure::Counts::fromJson(const QJsonObject &object) {
    Counts counts;
    for (const Named &one : named)
        counts.*one.count = object.value(one.name).toInteger();
    counts.sentenceLengths = mapFrom(object.value("sentence_lengths"_L1));
    counts.paragraphLengths = mapFrom(object.value("paragraph_lengths"_L1));
    counts.variety = object.value("variety"_L1).toDouble();
    for (const auto &chapterWords : object.value("chapters"_L1).toArray())
        counts.chapters << chapterWords.toInteger();
    return counts;
}

QString StyleMeasure::languageOf(QStringView said, QStringView text) {
    if (const QString code = said.trimmed().left(2).toString().toLower(); !code.isEmpty())
        return StyleLexicon::of(code) ? code : QString();
    // A page or two tells it.
    const std::vector<Word> words = wordsOf(text.left(20000));
    QString best;
    size_t most = words.size() / 10;
    for (const QString &code : StyleLexicon::languages()) {
        const StyleLexicon::Words &lists = *StyleLexicon::of(code);
        const auto hits = static_cast<size_t>(
            std::ranges::count_if(words, [&lists](const Word &word) { return lists.everyday.contains(word.text.toString().toLower()); }));
        if (hits > most) {
            most = hits;
            best = code;
        }
    }
    return best;
}

QList<bool> StyleMeasure::speechIn(QStringView text) {
    QList<bool> speech(text.size(), false);
    const QStringView start = text.trimmed();
    if (!start.isEmpty() && isDash(start.front())) {
        bool spoken = false;
        for (qsizetype at = 0; at < text.size(); ++at) {
            if (isDash(text[at]))
                spoken = !spoken;
            else
                speech[at] = spoken;
        }
        return speech;
    }
    QStringView closers;
    for (qsizetype at = 0; at < text.size(); ++at) {
        if (!closers.isEmpty()) {
            if (closes(text, at, closers))
                closers = {};
            else
                speech[at] = true;
            continue;
        }
        // A ‘ opens only before a word, and after none.
        if (text[at] == QChar(0x2018) && at > 0 && text[at - 1].isLetterOrNumber())
            continue;
        closers = closersOf(text[at]);
    }
    return speech;
}

StyleMeasure::Measurer::Measurer(QString language, bool wrapped) : m_language(std::move(language)), m_wrapped(wrapped) {}

void StyleMeasure::Measurer::word(const QString &folded, bool spoken) {
    ++m_counts.words;
    if (std::ranges::count_if(folded, [](QChar c) { return c.isLetter(); }) > 6)
        ++m_counts.longWords;
    m_window.insert(folded);
    if (++m_inWindow == window) {
        m_counts.variety += static_cast<double>(m_window.size()) / window;
        ++m_counts.windows;
        m_window.clear();
        m_inWindow = 0;
    }
    if (spoken) {
        ++m_counts.dialogueWords;
        return;
    }
    ++m_counts.narration;
    const StyleLexicon::Words *lists = StyleLexicon::of(m_language);
    if (!lists)
        return;
    for (const QString &part : partsOf(folded, m_language)) {
        m_counts.first += lists->first.contains(part) ? 1 : 0;
        m_counts.second += lists->second.contains(part) ? 1 : 0;
        m_counts.third += lists->third.contains(part) ? 1 : 0;
        m_counts.inner += lists->inner.contains(part) ? 1 : 0;
        const bool ended = lists->pastEndsInEd && part.size() > 3 && part.endsWith("ed"_L1);
        m_counts.past += ended || lists->past.contains(part) ? 1 : 0;
        m_counts.present += lists->present.contains(part) ? 1 : 0;
    }
}

StyleMeasure::Measurer::Spoken StyleMeasure::Measurer::paragraph(QStringView text) {
    const std::vector<Word> words = wordsOf(text);
    if (words.empty())
        return {};
    const QList<bool> speech = speechIn(text);
    Spoken spoken{.words = static_cast<qint64>(words.size()), .dialogue = 0};
    for (const Word &one : words) {
        const bool said = speech.at(one.start);
        spoken.dialogue += said ? 1 : 0;
        word(one.text.toString().toLower(), said);
    }
    // The sentences, each as long as the words that start in it.
    QTextBoundaryFinder finder(QTextBoundaryFinder::Sentence, text.data(), text.size());
    size_t next = 0;
    for (qsizetype end = finder.toNextBoundary(); end >= 0; end = finder.toNextBoundary()) {
        int length = 0;
        for (; next < words.size() && words[next].start < end; ++next)
            ++length;
        if (length == 0)
            continue;
        ++m_counts.sentences;
        ++m_counts.sentenceLengths[std::min(length, longestSentence)];
    }
    return spoken;
}

qint64 StyleMeasure::Measurer::section(QStringView text) {
    const qint64 before = m_counts.words;
    if (m_wrapped) {
        // A page is one run of text: a word cut over two lines made whole, the lines joined.
        QString page = text.toString();
        page.remove(u"-\n"_s).replace(u'\n', u' ');
        paragraph(page);
    } else {
        std::vector<Spoken> paragraphs;
        for (const QStringView line : text.split(u'\n'))
            if (const Spoken one = paragraph(line); one.words > 0)
                paragraphs.push_back(one);
        for (size_t at = 0; at < paragraphs.size(); ++at) {
            const Spoken &one = paragraphs[at];
            ++m_counts.paragraphs;
            m_counts.paragraphWords += one.words;
            const auto bucket = static_cast<int>(std::min<qint64>((one.words - 1) / paragraphStep * paragraphStep, longestParagraph));
            ++m_counts.paragraphLengths[bucket];
            const bool between = at > 0 && at + 1 < paragraphs.size() && paragraphs[at - 1].dialogue > 0 && paragraphs[at + 1].dialogue > 0;
            if (one.dialogue > 0 || between)
                m_counts.sceneWords += one.words;
        }
    }
    // A flowing book's sections are its chapters; a title page is none.
    constexpr qint64 leastChapter = 20;
    if (!m_wrapped && m_counts.words - before >= leastChapter)
        m_counts.chapters << m_counts.words - before;
    return m_counts.words - before;
}

StyleMeasure::Counts StyleMeasure::Measurer::take() {
    m_window.clear();
    m_inWindow = 0;
    return std::exchange(m_counts, {});
}

QJsonObject StyleMeasure::metrics(const Counts &counts, const QString &language) {
    QJsonObject object{{"words", counts.words}, {"sentences", counts.sentences}};
    if (counts.words == 0 || counts.sentences == 0)
        return object;
    static constexpr std::array sentenceRanges{1, 6, 11, 16, 21, 26, 31, 41, 51};
    object.insert("sentence_length",
                  QJsonObject{{"mean", rounded(static_cast<double>(counts.words) / static_cast<double>(counts.sentences))},
                              {"median", lengthAt(counts.sentenceLengths, counts.sentences, 0.5)},
                              {"p90", lengthAt(counts.sentenceLengths, counts.sentences, 0.9)},
                              {"histogram", histogram(counts.sentenceLengths, sentenceRanges, 0)}});
    if (counts.paragraphs > 0) {
        static constexpr std::array paragraphRanges{1, 21, 51, 101, 201};
        object.insert("paragraph_length",
                      QJsonObject{{"mean", rounded(static_cast<double>(counts.paragraphWords) / static_cast<double>(counts.paragraphs))},
                                  {"histogram", histogram(counts.paragraphLengths, paragraphRanges, 1)}});
        object.insert("scene_share", share(counts.sceneWords, counts.paragraphWords));
    }
    object.insert("dialogue_share", share(counts.dialogueWords, counts.words));
    if (counts.windows > 0)
        object.insert("vocabulary", QJsonObject{{"variety", rounded(counts.variety / static_cast<double>(counts.windows), 3)}});
    if (!language.isEmpty()) {
        object.insert("reading_level", readingLevel(counts));
        if (const QString view = pointOfView(counts); !view.isEmpty())
            object.insert("point_of_view", view);
        if (const QString told = tense(counts); !told.isEmpty())
            object.insert("tense", told);
    }
    if (!counts.chapters.isEmpty()) {
        QJsonArray lengths;
        for (const qint64 chapterWords : counts.chapters)
            lengths << chapterWords;
        object.insert("chapter_words", lengths);
    }
    return object;
}
