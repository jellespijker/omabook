#include "pluginmarkmatch.h"

#include <QHash>
#include <QString>
#include <algorithm>
#include <ranges>
#include <tuple>

#include "textmarks.h"

namespace PluginMarkMatch {

namespace {

// Characters that take no room on the page: a soft hyphen, a zero width space or joiner, a byte order mark.
[[nodiscard]] bool unseen(QChar c) { return c == QChar(0x00AD) || c == QChar(0x200B) || c == QChar(0x2060) || c == QChar(0xFEFF); }
// White space, and what stands for a picture in a shown chapter.
[[nodiscard]] bool blank(QChar c) { return c.isSpace() || c == QChar::ObjectReplacementCharacter; }
[[nodiscard]] bool wordChar(QChar c) { return c.isLetterOrNumber() || c.isMark() || c.isSurrogate(); }
// What parts the thousands or the decimals of a number.
[[nodiscard]] bool separator(QChar c) {
    return c == u'.' || c == u',' || c == u'\'' || c == QChar(0x2019) || c == QChar(0x066B) || c == QChar(0x066C);
}

// A text without what doesn't count, and where each of its characters is in the one it was made of.
struct Plain {
    QString text;
    QList<qsizetype> at;

    explicit Plain(QStringView shown) {
        text.reserve(shown.size());
        at.reserve(shown.size());
        for (qsizetype i = 0; i < shown.size(); ++i) {
            const QChar c = shown[i];
            if (unseen(c) || (blank(c) && text.endsWith(u' ')))
                continue;
            text += blank(c) ? QChar(u' ') : c;
            at << i;
        }
    }
};

[[nodiscard]] QString plain(const QString &text) { return Plain(text).text.trimmed(); }

[[nodiscard]] QList<QStringView> wordsOf(QStringView text) {
    QList<QStringView> found;
    for (const TextMarks::Word &word : TextMarks::words(text))
        found << text.mid(word.start, word.length);
    return found;
}

// Whether words at [start, end) of a text are whole: not cut out of a longer word or number.
[[nodiscard]] bool whole(QStringView text, qsizetype start, qsizetype end) {
    const auto at = [text](qsizetype i) { return i >= 0 && i < text.size() ? text[i] : QChar(u' '); };
    const QChar first = at(start);
    const QChar last = at(end - 1);
    if (wordChar(first) && wordChar(at(start - 1)))
        return false;
    if (wordChar(last) && wordChar(at(end)))
        return false;
    if (first.isDigit() && separator(at(start - 1)) && at(start - 2).isDigit())
        return false;
    return !(last.isDigit() && separator(at(end)) && at(end + 1).isDigit());
}

// A mark made ready to be looked for.
struct Wanted {
    QString text, before, after;
    // The neighbours' words; empty when there are none to compare, and then they are compared as written.
    QList<QStringView> beforeWords, afterWords;
};

// The words of the text, to compare neighbours with.
class Words {
public:
    explicit Words(QStringView text) : m_text(text), m_words(TextMarks::words(text)) {}

    [[nodiscard]] bool precede(qsizetype start, const Wanted &wanted) const {
        if (wanted.before.isEmpty())
            return true;
        if (wanted.beforeWords.isEmpty())
            return m_text.left(start).trimmed().endsWith(wanted.before);
        const auto next = std::ranges::lower_bound(m_words, start, {}, &TextMarks::Word::start) - m_words.begin();
        const qsizetype count = wanted.beforeWords.size();
        return next >= count && same(next - count, wanted.beforeWords);
    }
    [[nodiscard]] bool follow(qsizetype end, const Wanted &wanted) const {
        if (wanted.after.isEmpty())
            return true;
        if (wanted.afterWords.isEmpty())
            return m_text.mid(end).trimmed().startsWith(wanted.after);
        const auto next = std::ranges::lower_bound(m_words, end, {}, &TextMarks::Word::start) - m_words.begin();
        return next + wanted.afterWords.size() <= m_words.size() && same(next, wanted.afterWords);
    }

private:
    [[nodiscard]] bool same(qsizetype from, const QList<QStringView> &words) const {
        for (qsizetype i = 0; i < words.size(); ++i)
            if (m_text.mid(m_words.at(from + i).start, m_words.at(from + i).length) != words.at(i))
                return false;
        return true;
    }

    QStringView m_text;
    QList<TextMarks::Word> m_words;
};

// How far the first word of what is looked for reaches from `at`: a whole run
// of letters and digits, or the one sign there. Marks are kept by it, so each
// place of the text is compared with those that can start there alone.
[[nodiscard]] QStringView headAt(QStringView text, qsizetype at) {
    qsizetype end = at;
    while (end < text.size() && wordChar(text[end]))
        ++end;
    return text.mid(at, std::max<qsizetype>(1, end - at));
}

} // namespace

QList<Found> find(QStringView text, std::span<const PluginMarks::Mark> marks) {
    QList<Wanted> wanted;
    wanted.reserve(static_cast<qsizetype>(marks.size()));
    for (const PluginMarks::Mark &mark : marks)
        wanted.append({plain(mark.text), plain(mark.before), plain(mark.after), {}, {}});
    QHash<QStringView, QList<qsizetype>> byHead;
    // The list is whole now, so views into its strings stay good.
    for (qsizetype i = 0; i < wanted.size(); ++i) {
        Wanted &one = wanted[i];
        one.beforeWords = wordsOf(one.before);
        one.afterWords = wordsOf(one.after);
        if (!one.text.isEmpty())
            byHead[headAt(one.text, 0)] << i;
    }
    QList<Found> found;
    if (byHead.isEmpty())
        return found;
    const Plain shown(text);
    const QStringView all(shown.text);
    const Words words(all);
    for (qsizetype at = 0; at < all.size(); ++at) {
        // Inside a word nothing starts.
        if (at > 0 && wordChar(all[at]) && wordChar(all[at - 1]))
            continue;
        const auto candidates = byHead.constFind(headAt(all, at));
        if (candidates == byHead.cend())
            continue;
        for (const qsizetype index : *candidates) {
            const Wanted &one = wanted.at(index);
            const qsizetype end = at + one.text.size();
            if (!all.mid(at).startsWith(one.text) || !whole(all, at, end) || !words.precede(at, one) || !words.follow(end, one))
                continue;
            const qsizetype start = shown.at.at(at);
            found.append({start, shown.at.at(end - 1) + 1 - start, index});
        }
    }
    std::ranges::sort(found, {}, [](const Found &one) { return std::tuple{one.start, one.mark}; });
    return found;
}

} // namespace PluginMarkMatch
