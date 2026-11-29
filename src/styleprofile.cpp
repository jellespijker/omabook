#include "styleprofile.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>
#include <functional>
#include <memory>
#include <ranges>
#include <tuple>

#include "aiversions.h"
#include "booktext.h"
#include "formats.h"
#include "graphcontext.h"
#include "library.h"

using namespace Qt::StringLiterals;

namespace {

// A flowing book is kept in at most about this many parts, a paged one in
// fewer and no shorter than a few pages: fine enough to follow a reader, and
// few enough in the log, which only grows.
constexpr qsizetype flowParts = 60, pageParts = 40, leastPagePart = 8000;
// The words a book's language is told by.
constexpr qsizetype languageSample = 20000;
constexpr int hashKept = 16;

// The first of a book's files Omabook reads itself, and its hash.
struct File {
    QString path, hash;
};

[[nodiscard]] std::optional<File> fileOf(const Library &library, qint64 bookId) {
    const QList<FormatFile> files = library.formatFiles(bookId);
    const auto book = library.book(bookId);
    for (const QString &format : book ? book->formats : QStringList())
        if (Formats::readable(format) && Formats::ownFormat(format))
            for (const FormatFile &file : files)
                if (file.format == format)
                    return File{library.formatPath(bookId, format), file.hash.left(hashKept)};
    return std::nullopt;
}

[[nodiscard]] QString compact(const QJsonObject &object) { return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact)); }
[[nodiscard]] QJsonObject parsed(const QString &value) { return QJsonDocument::fromJson(value.toUtf8()).object(); }

// Where each chapter of a paged book starts, after the first: its top-level contents.
[[nodiscard]] QList<int> chapterStarts(const Document &document) {
    QList<int> starts;
    for (const TocEntry &entry : document.toc())
        if (entry.level == 0 && entry.section > 0 && (starts.isEmpty() || entry.section > starts.last()))
            starts << entry.section;
    return starts;
}

[[nodiscard]] QList<StyleProfile::Part> partsOf(const Document &document, const QString &language) {
    const bool flows = document.kind() == Document::Flow;
    const BookText text(document);
    qsizetype length = 0;
    for (int section = 0; section < text.sections(); ++section)
        length += text.text(section).size();
    const qsizetype target = flows ? length / flowParts : std::max(length / pageParts, leastPagePart);
    // A paged book's chapters are those of its contents, when it has any.
    const QList<int> starts = flows ? QList<int>() : chapterStarts(document);
    StyleMeasure::Measurer measurer(language, !flows);
    QList<StyleProfile::Part> parts;
    qsizetype filled = 0;
    qint64 chapter = 0;
    for (int section = 0; section < text.sections(); ++section) {
        chapter += measurer.section(text.text(section));
        if (!starts.isEmpty() && (section + 1 == text.sections() || starts.contains(section + 1)))
            measurer.chapter(std::exchange(chapter, 0));
        filled += text.text(section).size();
        if (filled < target && section + 1 < text.sections())
            continue;
        filled = 0;
        StyleMeasure::Counts counts = measurer.take();
        if (counts.words > 0)
            parts.append({.end = {.section = section, .fraction = flows ? 1.0 : 0.0}, .counts = std::move(counts)});
    }
    return parts;
}

// The measurement to tell of those kept: of one of the book's own files where
// there is one, of the newest version, and of the latest written. Another
// computer's, of a file this one doesn't have, may sit beside it.
[[nodiscard]] QList<GraphFact> chosen(const Library &library, qint64 bookId, const QList<GraphFact> &facts) {
    QStringList here;
    for (const FormatFile &file : library.formatFiles(bookId))
        here << file.hash.left(hashKept);
    const auto rank = [&here](const GraphFact &fact) {
        const QJsonObject value = parsed(fact.value);
        return std::tuple{value.value("v"_L1).toInt() <= StyleMeasure::version, here.contains(value.value("file"_L1).toString()),
                          value.value("v"_L1).toInt(), fact.id};
    };
    const GraphFact *best = nullptr;
    for (const GraphFact &fact : facts)
        if (fact.kind == "style"_L1 && (!best || rank(*best) < rank(fact)))
            best = &fact;
    if (!best)
        return {};
    const QJsonObject of = parsed(best->value);
    QList<GraphFact> set;
    for (const GraphFact &fact : facts) {
        const QJsonObject value = parsed(fact.value);
        if (fact.kind == "style"_L1 && value.value("file"_L1) == of.value("file"_L1) && value.value("v"_L1) == of.value("v"_L1))
            set << fact;
    }
    return set;
}

// What was said of each chapter, the latest word of each, in order.
[[nodiscard]] QList<std::pair<GraphFact, StyleProfile::Chapter>> chaptersIn(const QList<GraphFact> &facts) {
    QMap<int, GraphFact> latest;
    for (const GraphFact &fact : facts) {
        if (fact.kind != "style.chapter"_L1)
            continue;
        const auto known = latest.constFind(fact.revealed.place.section);
        if (known == latest.cend() || known->id < fact.id)
            latest.insert(fact.revealed.place.section, fact);
    }
    QList<std::pair<GraphFact, StyleProfile::Chapter>> chapters;
    for (const GraphFact &fact : std::as_const(latest)) {
        StyleProfile::Chapter chapter = StyleProfile::Chapter::fromJson(parsed(fact.value));
        chapter.end = fact.revealed.place.inBook();
        chapters.append({fact, chapter});
    }
    return chapters;
}

// The words met most, at most `most` of them, those met as often in the list's order.
[[nodiscard]] QJsonArray mostOf(const QList<StyleProfile::Chapter> &chapters, QStringList StyleProfile::Chapter::*said,
                                const QStringList &list, qsizetype most) {
    QHash<QString, int> counts;
    for (const StyleProfile::Chapter &chapter : chapters)
        for (const QString &word : chapter.*said)
            ++counts[word];
    QStringList met = list;
    met.removeIf([&counts](const QString &word) { return !counts.contains(word); });
    std::ranges::stable_sort(met, std::ranges::greater{}, [&counts](const QString &word) { return counts.value(word); });
    return QJsonArray::fromStringList(met.mid(0, most));
}

[[nodiscard]] QString paceOf(const QList<StyleProfile::Chapter> &chapters) {
    QString most;
    qsizetype times = 0;
    for (const QString &pace : StyleProfile::paces())
        if (const auto met = std::ranges::count(chapters, pace, &StyleProfile::Chapter::pace); met > times) {
            most = pace;
            times = met;
        }
    return most;
}

// What is said across chapters: the words met most.
[[nodiscard]] QJsonObject summary(const QList<StyleProfile::Chapter> &chapters) {
    using StyleProfile::Chapter;
    QJsonObject object{{"tone", mostOf(chapters, &Chapter::tone, StyleProfile::tones(), 3)},
                       {"voice", mostOf(chapters, &Chapter::voice, StyleProfile::voices(), 3)},
                       {"tropes", mostOf(chapters, &Chapter::tropes, StyleProfile::tropes(), 5)}};
    if (const QString pace = paceOf(chapters); !pace.isEmpty())
        object.insert("pace", pace);
    return object;
}

[[nodiscard]] QString only(const QJsonValue &value, const QStringList &list) {
    const QString word = value.toString();
    return list.contains(word) ? word : QString();
}

[[nodiscard]] QStringList onlyOf(const QJsonValue &value, const QStringList &list, qsizetype most) {
    QStringList words;
    for (const auto &entry : value.toArray())
        if (const QString word = only(entry, list); !word.isEmpty() && !words.contains(word) && words.size() < most)
            words << word;
    return words;
}

// A book's profile cut at its reader's place; `otherwise` gives a
// measurement for a book the graph holds none of, when there is one to give.
[[nodiscard]] StyleProfile::Profile told(const Graph &graph, qint64 bookId,
                                         const std::function<std::optional<StyleProfile::Measured>()> &otherwise) {
    using StyleProfile::Chapter;
    const Library &library = graph.library();
    StyleProfile::Profile profile;
    profile.book = bookId;
    if (!graph.sees(bookId) || !library.book(bookId))
        return profile;
    const GraphContext::Reach reach = GraphContext::reachOf(library, bookId);
    profile.begun = reach.any;
    profile.whole = reach.all;
    const QList<GraphFact> facts = graph.styleFacts(bookId);
    const auto take = [&profile, &reach](const GraphPlace &at, const StyleMeasure::Counts &counts) {
        profile.sections = std::max(profile.sections, at.section + 1);
        if (!reach.covers(at))
            return;
        profile.counts += counts;
        profile.sectionsRead = std::max(profile.sectionsRead, at.section + 1);
    };
    QList<GraphFact> set = chosen(library, bookId, facts);
    std::ranges::sort(set, {}, [](const GraphFact &fact) { return fact.revealed.place.inBook(); });
    for (const GraphFact &fact : std::as_const(set)) {
        const QJsonObject value = parsed(fact.value);
        profile.measured = true;
        profile.language = value.value("language"_L1).toString();
        take(fact.revealed.place, StyleMeasure::Counts::fromJson(value.value("counts"_L1).toObject()));
    }
    // A book not begun is told nothing of, so it isn't read for it.
    if (set.isEmpty() && reach.any) {
        if (const std::optional<StyleProfile::Measured> found = otherwise()) {
            profile.measured = true;
            profile.language = found->language;
            for (const StyleProfile::Part &part : found->parts)
                take({bookId, part.end}, part.counts);
        }
    }
    for (const auto &[fact, chapter] : chaptersIn(facts))
        if (reach.covers(fact.revealed.place))
            profile.chapters << chapter;
    return profile;
}

} // namespace

QStringList StyleProfile::paces() { return {u"slow"_s, u"steady"_s, u"brisk"_s, u"breathless"_s}; }

QStringList StyleProfile::turns() { return {u"inciting"_s, u"complication"_s, u"midpoint"_s, u"reversal"_s, u"climax"_s, u"resolution"_s}; }

QStringList StyleProfile::tones() {
    return {u"warm"_s,  u"bleak"_s, u"playful"_s, u"ominous"_s, u"melancholy"_s,     u"hopeful"_s,
            u"tense"_s, u"comic"_s, u"solemn"_s,  u"wistful"_s, u"matter-of-fact"_s, u"dreamlike"_s};
}

QStringList StyleProfile::voices() {
    return {u"plain"_s, u"lyrical"_s, u"wry"_s, u"formal"_s, u"colloquial"_s, u"ornate"_s, u"terse"_s, u"analytical"_s};
}

QStringList StyleProfile::tropes() {
    return {u"quest"_s,           u"coming-of-age"_s,     u"found-family"_s, u"reluctant-hero"_s, u"mentor"_s,   u"rivals"_s,
            u"slow-romance"_s,    u"enemies-to-allies"_s, u"revenge"_s,      u"investigation"_s,  u"heist"_s,    u"ticking-clock"_s,
            u"secret-identity"_s, u"betrayal"_s,          u"redemption"_s,   u"journey-home"_s,   u"stranger"_s, u"unreliable-narrator"_s,
            u"frame-story"_s,     u"flashbacks"_s,        u"survival"_s,     u"intrigue"_s};
}

QJsonObject StyleProfile::Chapter::toJson() const {
    QJsonObject object{{"tension", tension},
                       {"tone", QJsonArray::fromStringList(tone)},
                       {"voice", QJsonArray::fromStringList(voice)},
                       {"tropes", QJsonArray::fromStringList(tropes)}};
    if (!pace.isEmpty())
        object.insert("pace", pace);
    if (!turn.isEmpty())
        object.insert("turn", turn);
    return object;
}

StyleProfile::Chapter StyleProfile::Chapter::fromJson(const QJsonObject &object) {
    Chapter chapter;
    chapter.tension = std::clamp(object.value("tension"_L1).toInt(), 0, 10);
    chapter.pace = only(object.value("pace"_L1), paces());
    chapter.turn = only(object.value("turn"_L1), turns());
    chapter.tone = onlyOf(object.value("tone"_L1), tones(), 3);
    chapter.voice = onlyOf(object.value("voice"_L1), voices(), 3);
    chapter.tropes = onlyOf(object.value("tropes"_L1), StyleProfile::tropes(), 4);
    return chapter;
}

std::expected<StyleProfile::Measured, Failure> StyleProfile::measured(const Library &library, qint64 bookId) {
    const auto book = library.book(bookId);
    if (!book)
        return std::unexpected(Failure{Failure::Code::NoSuchBook, {QString::number(bookId)}});
    const std::optional<File> file = fileOf(library, bookId);
    if (!file)
        return std::unexpected(Failure{Failure::Code::StyleNoText, {}});
    const auto document = Formats::opened(file->path);
    if (!document)
        return std::unexpected(document.error());
    QString sample;
    for (int section = 0; section < (*document)->count() && sample.size() < languageSample; ++section)
        sample += (*document)->text(section) + u'\n';
    Measured measured{.language = StyleMeasure::languageOf(book->meta.language, sample), .file = file->hash, .parts = {}};
    measured.parts = partsOf(**document, measured.language);
    if (measured.parts.isEmpty())
        return std::unexpected(Failure{Failure::Code::StyleNoText, {}});
    return measured;
}

bool StyleProfile::readable(const Library &library, qint64 bookId) { return fileOf(library, bookId).has_value(); }

bool StyleProfile::kept(const Library &library, qint64 bookId) {
    const std::optional<File> file = fileOf(library, bookId);
    const QList<GraphFact> facts = Graph(library).styleFacts(bookId);
    return std::ranges::any_of(facts, [&file](const GraphFact &fact) {
        const QJsonObject value = parsed(fact.value);
        return fact.kind == "style"_L1 && value.value("v"_L1).toInt() >= StyleMeasure::version
               && (!file || value.value("file"_L1).toString() == file->hash);
    });
}

std::expected<bool, Failure> StyleProfile::keep(const Library &library, qint64 bookId, bool again) {
    if (!again && kept(library, bookId))
        return false;
    const auto found = measured(library, bookId);
    if (!found)
        return std::unexpected(found.error());
    const Library::Batch batch(library);
    Graph graph(library);
    const qint64 node = graph.bookNode(bookId);
    QList<std::pair<QString, GraphPlace>> facts;
    for (const Part &part : found->parts) {
        // "at" keeps two parts that count alike two facts, as a fact is told from another by its value.
        QJsonObject value{{"v", StyleMeasure::version}, {"file", found->file}, {"at", part.end.section}, {"counts", part.counts.toJson()}};
        if (!found->language.isEmpty())
            value.insert("language", found->language);
        facts.append({compact(value), GraphPlace{bookId, part.end}});
    }
    // What was measured before goes; what comes out the same stays as it is.
    for (const GraphFact &before : graph.styleFacts(bookId))
        if (before.kind == "style"_L1 && std::ranges::none_of(facts, [&before](const auto &fact) { return fact.first == before.value; }))
            graph.forgetFact(before.id);
    for (const auto &[value, place] : std::as_const(facts))
        if (graph.learn(node, u"style"_s, value, GraphMoment{place, {}}) == 0)
            return std::unexpected(Failure{Failure::Code::StyleNotKept, {}});
    return true;
}

void StyleProfile::keepChapters(const Library &library, qint64 bookId, const QList<Chapter> &chapters) {
    if (chapters.isEmpty())
        return;
    const Library::Batch batch(library);
    Graph graph(library);
    const qint64 node = graph.bookNode(bookId);
    const QList<GraphFact> before = graph.styleFacts(bookId);
    for (const Chapter &chapter : chapters) {
        // "at" for the same reason a part has it.
        QJsonObject said = chapter.toJson();
        said.insert("at", chapter.end.section);
        said.insert("v", AiVersions::current(AiVersions::Feature::Style));
        const QString value = compact(said);
        for (const GraphFact &fact : before)
            if (fact.kind == "style.chapter"_L1 && fact.revealed.place.section == chapter.end.section && fact.value != value)
                graph.forgetFact(fact.id);
        graph.learn(node, u"style.chapter"_s, value, GraphMoment{{bookId, chapter.end}, {}});
    }
}

QList<GraphPlace> StyleProfile::olderChapters(const Library &library, qint64 bookId) {
    // A chapter said before versions were kept was said by the first.
    QMap<int, std::pair<int, GraphPlace>> newest;
    for (const GraphFact &fact : Graph(library).styleFacts(bookId)) {
        if (fact.kind != "style.chapter"_L1)
            continue;
        auto &[version, place] = newest[fact.revealed.place.section];
        version = std::max(version, parsed(fact.value).value("v"_L1).toInt(1));
        place = fact.revealed.place;
    }
    QList<GraphPlace> older;
    for (const auto &[version, place] : std::as_const(newest))
        if (version < AiVersions::current(AiVersions::Feature::Style))
            older << place;
    return older;
}

QList<int> StyleProfile::describedSections(const Library &library, qint64 bookId) {
    QList<int> sections;
    for (const auto &[fact, chapter] : chaptersIn(Graph(library).styleFacts(bookId)))
        sections << chapter.end.section;
    return sections;
}

StyleProfile::Profile StyleProfile::of(const Graph &graph, qint64 bookId, bool measure) {
    return told(graph, bookId, [&graph, bookId, measure] -> std::optional<Measured> {
        if (!measure)
            return std::nullopt;
        const auto found = measured(graph.library(), bookId);
        return found ? std::optional(*found) : std::nullopt;
    });
}

StyleProfile::Profile StyleProfile::ofUnkept(const Graph &graph, qint64 bookId, const Measured &unkept) {
    return told(graph, bookId, [&unkept] { return std::optional(unkept); });
}

QJsonObject StyleProfile::toJson(const Profile &profile) {
    QJsonObject object{{"book", profile.book}, {"begun", profile.begun}, {"whole", profile.whole}, {"measured", profile.measured}};
    if (!profile.language.isEmpty())
        object.insert("language", profile.language);
    if (profile.sections > 0)
        object.insert("sections", profile.sections);
    if (profile.counts.words > 0)
        object.insert("measures", StyleMeasure::metrics(profile.counts, profile.language));
    if (!profile.chapters.isEmpty()) {
        QJsonObject described = summary(profile.chapters);
        QJsonArray chapters;
        QJsonArray turned;
        for (const Chapter &chapter : profile.chapters) {
            QJsonObject entry = chapter.toJson();
            entry.insert("section", chapter.end.section);
            chapters << entry;
            if (!chapter.turn.isEmpty())
                turned << QJsonObject{{"section", chapter.end.section}, {"turn", chapter.turn}};
        }
        described.insert("chapters", chapters);
        described.insert("turns", turned);
        object.insert("described", described);
    }
    return object;
}

QList<qint64> StyleProfile::booksOf(const Graph &graph, const QString &author) {
    QList<qint64> books;
    for (const Book &book : graph.library().books())
        if (book.meta.authors.contains(author.simplified(), Qt::CaseInsensitive) && graph.sees(book.id))
            books << book.id;
    return books;
}

QJsonObject StyleProfile::together(const QList<Profile> &profiles) {
    StyleMeasure::Counts counts;
    QList<Chapter> chapters;
    QStringList languages;
    QJsonArray books;
    for (const Profile &profile : profiles) {
        if (profile.counts.words == 0 && profile.chapters.isEmpty())
            continue;
        counts += profile.counts;
        chapters << profile.chapters;
        if (profile.counts.words > 0 && !languages.contains(profile.language))
            languages << profile.language;
        books << toJson(profile);
    }
    QJsonObject object{{"books", books}};
    // Books in several languages have no point of view, tense or reading level together.
    const QString language = languages.size() == 1 ? languages.first() : QString();
    if (!language.isEmpty())
        object.insert("language", language);
    if (counts.words > 0) {
        // The chapters' lengths are each book's own.
        counts.chapters.clear();
        object.insert("measures", StyleMeasure::metrics(counts, language));
    }
    if (!chapters.isEmpty())
        object.insert("described", summary(chapters));
    return object;
}

QJsonObject StyleProfile::ofAuthor(const Graph &graph, const QString &author, bool measure) {
    QList<Profile> profiles;
    for (const qint64 book : booksOf(graph, author))
        profiles << of(graph, book, measure);
    QJsonObject object = together(profiles);
    object.insert("author", author.simplified());
    return object;
}
