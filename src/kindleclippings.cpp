#include "kindleclippings.h"

#include <QDateTime>
#include <QLocale>
#include <QRegularExpression>
#include <array>
#include <optional>

using namespace Qt::StringLiterals;

namespace {

// The words a Kindle's header line starts with, in the languages it is most
// often set to, for each kind of entry.
struct Kind {
    QString kind;
    std::array<QString, 5> words;
};

[[nodiscard]] const std::array<Kind, 3> &kinds() {
    static const std::array<Kind, 3> known{
        Kind{u"highlight"_s, {u"Your Highlight"_s, u"Ihre Markierung"_s, u"Uw markering"_s, u"Votre surlignement"_s, u"Tu subrayado"_s}},
        Kind{u"note"_s, {u"Your Note"_s, u"Ihre Notiz"_s, u"Uw notitie"_s, u"Votre note"_s, u"Tu nota"_s}},
        Kind{u"bookmark"_s, {u"Your Bookmark"_s, u"Ihr Lesezeichen"_s, u"Uw bladwijzer"_s, u"Votre signet"_s, u"Tu marcador"_s}}};
    return known;
}

[[nodiscard]] std::optional<QString> kindOf(QStringView header) {
    const QStringView said = header.trimmed().sliced(header.trimmed().startsWith(u'-') ? 1 : 0).trimmed();
    for (const Kind &kind : kinds())
        for (const QString &words : kind.words)
            if (said.startsWith(words, Qt::CaseInsensitive))
                return kind.kind;
    return std::nullopt;
}

// The last number of the header's location ("Location 180-182" is 182), to
// join a note to the highlight it ends; none when it says no location.
[[nodiscard]] std::optional<int> lastLocation(QStringView header) {
    static const QRegularExpression location(uR"((?:Location|Position|Pos\.|posición|emplacement|locatie)\s+(\d+)(?:-(\d+))?)"_s,
                                             QRegularExpression::CaseInsensitiveOption);
    const auto match = location.matchView(header);
    if (!match.hasMatch())
        return std::nullopt;
    return (match.captured(2).isEmpty() ? match.captured(1) : match.captured(2)).toInt();
}

// "Added on Wednesday, 4 November 2026 08:00:00" (and the American order);
// other languages' dates are left unknown.
[[nodiscard]] qint64 momentOf(QStringView header) {
    const qsizetype at = header.indexOf(u"Added on "_s);
    if (at < 0)
        return 0;
    const QString when = header.sliced(at + 9).trimmed().toString();
    const QLocale english(QLocale::English);
    for (const QString &format : {u"dddd, d MMMM yyyy HH:mm:ss"_s, u"dddd, MMMM d, yyyy h:mm:ss AP"_s})
        if (const QDateTime moment = english.toDateTime(when, format); moment.isValid())
            return moment.toSecsSinceEpoch();
    return 0;
}

// "Title (Author; Another)": the title and its authors.
void nameOf(QStringView line, KindleClippings::Clipping &clipping) {
    const QStringView named = line.trimmed();
    const qsizetype open = named.lastIndexOf(u'(');
    if (!named.endsWith(u')') || open <= 0) {
        clipping.title = named.toString();
        return;
    }
    clipping.title = named.first(open).trimmed().toString();
    for (const QStringView author : named.sliced(open + 1).chopped(1).split(u';'))
        if (!author.trimmed().isEmpty())
            clipping.authors << author.trimmed().toString();
}

// One entry: its name line, its header and its words.
[[nodiscard]] std::optional<KindleClippings::Clipping> entryOf(QStringView entry) {
    const QList<QStringView> lines = entry.trimmed().split(u'\n');
    if (lines.size() < 2)
        return std::nullopt;
    const auto kind = kindOf(lines.at(1));
    if (!kind)
        return std::nullopt;
    KindleClippings::Clipping clipping;
    nameOf(lines.at(0), clipping);
    clipping.id = clipping.title + u'|' + lines.at(1).trimmed().toString();
    clipping.kind = *kind;
    QStringList words;
    for (const QStringView line : lines.sliced(2))
        words << line.trimmed().toString();
    clipping.quote = words.join(u' ').trimmed();
    clipping.created = momentOf(lines.at(1));
    return clipping;
}

} // namespace

QList<KindleClippings::Clipping> KindleClippings::read(QStringView text) {
    QString clean = text.toString();
    clean.remove(QChar(0xFEFF));
    clean.replace(u"\r\n"_s, u"\n"_s);
    QList<Clipping> clippings;
    std::optional<int> highlightEnds;
    for (const QStringView entry : QStringView(clean).split(u"=========="_s)) {
        auto read = entryOf(entry);
        if (!read)
            continue;
        const QStringView header = entry.trimmed().split(u'\n').at(1);
        // A note on the highlight just before it, which ends where it is: the two are one margin note.
        if (read->kind == u"note" && !clippings.isEmpty() && clippings.last().kind == u"highlight" && clippings.last().title == read->title
            && highlightEnds && highlightEnds == lastLocation(header)) {
            clippings.last().kind = u"margin-note"_s;
            clippings.last().note = read->quote;
            highlightEnds.reset();
            continue;
        }
        highlightEnds = read->kind == u"highlight" ? lastLocation(header) : std::nullopt;
        // A note on its own is the start of a margin note with no words of the book under it.
        if (read->kind == u"note") {
            read->kind = u"margin-note"_s;
            read->note = read->quote;
            read->quote.clear();
        }
        clippings << *read;
    }
    return clippings;
}
