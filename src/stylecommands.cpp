#include "stylecommands.h"

#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <expected>
#include <memory>
#include <print>
#include <tuple>

#include "airegistry.h"
#include "graph.h"
#include "library.h"
#include "settings.h"
#include "styledescribe.h"
#include "styleprofile.h"
#include "tenancy.h"

using namespace Qt::StringLiterals;

namespace {

constexpr auto usage =
    "Usage: omabook graph style <book> [options]\n\n"
    "How a book is written, kept in its knowledge graph: measured from its words on this computer (sentences, paragraphs,\n"
    "dialogue, tense, point of view, vocabulary, reading level, scene and summary, chapters), and, on request, each\n"
    "chapter's tone, voice, tension, pace, turns and tropes as the model for quick work describes them. Never past where\n"
    "you are in the book.\n\n"
    "  graph style <book>                         Show a book's profile\n"
    "  graph style author <name> [--collection c] An author's, their books put together\n"
    "  graph style measure <book>...|--all [--again]\n"
    "                                             Measure books and keep it; no AI\n"
    "  graph style describe <book> [--all] [--again]\n"
    "                                             Have the model describe the chapters read (--all: the whole book).\n"
    "                                             Their text is sent to the model for quick work.\n"
    "  graph style with-graph [on|off]            Whether building a book's graph describes the chapters read too\n"
    "                                             (on unless turned off).\n\n"
    "Every command takes --json and --library <folder>.";

void printLine(FILE *stream, const QString &text) {
    std::println(stream, "{}", qPrintable(text));
    std::ignore = fflush(stream); // Nothing better to do when the terminal is gone.
}

int failLine(const QString &why) {
    printLine(stderr, why);
    return 1;
}

void printJson(const QJsonObject &object) {
    printLine(stdout, QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Indented)).trimmed());
}

[[nodiscard]] QString words(const QJsonValue &list) {
    QStringList all;
    for (const auto &word : list.toArray())
        all << word.toString();
    return all.join(u", "_s);
}

[[nodiscard]] QString percent(const QJsonValue &share) { return QString::number(qRound(share.toDouble() * 100)) + u'%'; }

void printMeasures(const QJsonObject &measures) {
    const QJsonObject sentence = measures.value("sentence_length"_L1).toObject();
    printLine(stdout,
              u"%1 words in %2 sentences"_s.arg(measures.value("words"_L1).toInteger()).arg(measures.value("sentences"_L1).toInteger()));
    if (!sentence.isEmpty())
        printLine(stdout, u"Sentences: %1 words on average, half of them %2 or fewer, nine in ten %3 or fewer"_s
                              .arg(sentence.value("mean"_L1).toDouble())
                              .arg(sentence.value("median"_L1).toInt())
                              .arg(sentence.value("p90"_L1).toInt()));
    if (measures.contains("paragraph_length"_L1))
        printLine(stdout, u"Paragraphs: %1 words on average"_s.arg(measures["paragraph_length"_L1]["mean"_L1].toDouble()));
    if (measures.contains("dialogue_share"_L1))
        printLine(stdout, u"Dialogue: %1"_s.arg(percent(measures.value("dialogue_share"_L1))));
    if (measures.contains("scene_share"_L1))
        printLine(stdout, u"Told as scene: %1"_s.arg(percent(measures.value("scene_share"_L1))));
    if (measures.contains("point_of_view"_L1))
        printLine(stdout, u"Point of view: %1"_s.arg(measures.value("point_of_view"_L1).toString()));
    if (measures.contains("tense"_L1))
        printLine(stdout, u"Tense: %1"_s.arg(measures.value("tense"_L1).toString()));
    if (measures.contains("vocabulary"_L1))
        printLine(stdout,
                  u"Vocabulary: %1 different words in a hundred"_s.arg(qRound(measures["vocabulary"_L1]["variety"_L1].toDouble() * 100)));
    if (measures.contains("reading_level"_L1))
        printLine(stdout, u"Reading level: LIX %1, %2"_s.arg(measures["reading_level"_L1]["lix"_L1].toDouble())
                              .arg(measures["reading_level"_L1]["band"_L1].toString()));
}

void printDescribed(const QJsonObject &described) {
    for (const auto &[key, label] :
         {std::pair{"tone"_L1, "Tone"_L1}, std::pair{"voice"_L1, "Voice"_L1}, std::pair{"tropes"_L1, "Tropes"_L1}})
        if (const QString said = words(described.value(key)); !said.isEmpty())
            printLine(stdout, u"%1: %2"_s.arg(label, said));
    if (described.contains("pace"_L1))
        printLine(stdout, u"Pace: %1"_s.arg(described.value("pace"_L1).toString()));
    for (const auto &value : described.value("chapters"_L1).toArray()) {
        const QJsonObject chapter = value.toObject();
        QString line = u"  section %1: tension %2"_s.arg(chapter.value("section"_L1).toInt()).arg(chapter.value("tension"_L1).toInt());
        if (chapter.contains("turn"_L1))
            line += u", "_s + chapter.value("turn"_L1).toString();
        printLine(stdout, line);
    }
}

void printProfile(const QJsonObject &profile) {
    const bool author = profile.contains("author"_L1);
    if (author) {
        printLine(
            stdout,
            u"%1, from %2 of their books"_s.arg(profile.value("author"_L1).toString()).arg(profile.value("books"_L1).toArray().size()));
    } else if (!profile.value("begun"_L1).toBool()) {
        printLine(stdout, u"You haven't begun this book: its style is told as you read it."_s);
        return;
    } else if (!profile.value("whole"_L1).toBool()) {
        printLine(stdout, u"As far as you have read:"_s);
    }
    const QJsonObject measures = profile.value("measures"_L1).toObject();
    if (measures.isEmpty())
        printLine(stdout, u"Nothing measured yet."_s);
    else
        printMeasures(measures);
    printDescribed(profile.value("described"_L1).toObject());
}

struct Run {
    const QCommandLineParser &parser; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived stack context
    const Library &library;           // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived stack context
    QStringList words;                // after "graph style"

    int told(const QJsonObject &answer) const {
        if (parser.isSet("json"))
            printJson(answer);
        else
            printProfile(answer);
        return 0;
    }

    // The book a command names, or why it names none.
    [[nodiscard]] std::expected<qint64, QString> book(const QString &named) const {
        bool number = false;
        const qint64 id = named.toLongLong(&number);
        if (!number || !library.book(id))
            return std::unexpected(u"There is no book %1: name it by its number from omabook list."_s.arg(named));
        return id;
    }

    int show() const {
        const auto id = book(words.value(0));
        if (!id)
            return failLine(id.error());
        return told(StyleProfile::toJson(StyleProfile::of(Graph::ofReader(library, *id), *id)));
    }

    int author() const {
        const QString name = words.mid(1).join(u' ');
        const auto tenant = Tenancy::chosen(library, parser.value("collection"));
        if (!tenant)
            return failLine(tenant.error());
        const Graph graph = Graph::forTenant(library, *tenant);
        if (name.isEmpty() || StyleProfile::booksOf(graph, name).isEmpty())
            return failLine(u"There are no books of an author called \"%1\" there."_s.arg(name));
        return told(StyleProfile::ofAuthor(graph, name));
    }

    int measure() const {
        QList<qint64> books;
        if (parser.isSet("all"))
            for (const Book &one : library.books())
                books << one.id;
        for (const QString &named : words.mid(1)) {
            const auto id = book(named);
            if (!id)
                return failLine(id.error());
            books << *id;
        }
        if (books.isEmpty())
            return failLine(u"Name the books to measure, or --all."_s);
        int measured = 0;
        QJsonArray left;
        for (const qint64 id : std::as_const(books)) {
            const auto kept = StyleProfile::keep(library, id, parser.isSet("again"));
            if (!kept)
                left << QJsonObject{{"book", id}, {"why", kept.error().text()}};
            else if (*kept)
                ++measured;
        }
        if (parser.isSet("json")) {
            printJson({{"measured", measured}, {"left_out", left}});
        } else {
            printLine(stdout, u"Measured %1 books."_s.arg(measured));
            for (const auto &value : std::as_const(left)) {
                const QJsonObject one = value.toObject();
                printLine(stderr, u"Book %1: %2"_s.arg(one.value("book"_L1).toInteger()).arg(one.value("why"_L1).toString()));
            }
        }
        // A whole library has books that can't be measured; one named has to be.
        return left.isEmpty() || parser.isSet("all") ? 0 : 1;
    }

    int describe() const {
        const auto id = book(words.value(1));
        if (!id)
            return failLine(id.error());
        if (const auto kept = StyleProfile::keep(library, *id); !kept)
            return failLine(kept.error().text());
        const Settings settings;
        const StyleDescribe::Asker ask = StyleDescribe::waiting(AiRegistry::answerer(settings));
        const auto done = StyleDescribe::describe(library, *id, parser.isSet("all"), parser.isSet("again"), ask);
        if (!done)
            return failLine(done.error().text());
        if (parser.isSet("json")) {
            printJson(done->toJson());
        } else {
            if (done->nothingRead)
                printLine(stdout, u"You haven't begun this book, so nothing was sent; --all describes the whole of it."_s);
            else
                printLine(stdout, u"Described %1 chapters in %2 requests."_s.arg(done->chapters).arg(done->requests));
            for (const QString &problem : done->problems)
                printLine(stderr, problem);
        }
        return done->problems.isEmpty() ? 0 : 1;
    }
};

} // namespace

namespace {

// `with-graph`: the setting (#342), said or set. No library is needed.
int withGraph(const QStringList &words, bool json) {
    Settings settings;
    if (const QString said = words.value(1); said == "on"_L1 || said == "off"_L1)
        settings.setGraphDescribes(said == "on"_L1);
    else if (!said.isEmpty())
        return failLine(u"Say on or off, or neither to see which it is."_s);
    if (json)
        printJson({{"enabled", settings.graphDescribes()}});
    else
        printLine(stdout, settings.graphDescribes() ? u"Building a book's graph describes the chapters read too."_s
                                                    : u"Building a book's graph doesn't describe its chapters."_s);
    return 0;
}

} // namespace

int runStyleCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription(QString::fromLatin1(usage));
    parser.addOption({"json", "Print the result as JSON."});
    parser.addOption({"library", "Use the library in this folder instead of the current one, for this run only.", "folder"});
    parser.addOption({"collection", "author: the top-level collection (or \"unfiled\") whose books to put together.", "name"});
    parser.addOption({"all", "measure: every book; describe: the whole book, read or not."});
    parser.addOption({"again", "Measure or describe anew."});
    parser.addOption({{"h", "help"}, "Show this help."});
    QStringList rest = arguments;
    rest.removeAt(1);
    parser.process(rest);
    const QStringList given = parser.positionalArguments().mid(1); // past "style"
    if (given.isEmpty() || parser.isSet("help")) {
        printLine(stdout, QString::fromLatin1(usage));
        return 0;
    }
    if (given.first() == "with-graph"_L1)
        return withGraph(given, parser.isSet("json"));
    Library library(parser.isSet("library") ? parser.value("library") : Settings().libraryPath());
    library.onBringingUpToDate([](const QString &said) { printLine(stderr, said); });
    QString error;
    if (!library.open(&error))
        return failLine(error);
    const Run run{.parser = parser, .library = library, .words = given};
    const QString &sub = given.first();
    if (sub == "author"_L1)
        return run.author();
    if (sub == "measure"_L1)
        return run.measure();
    if (sub == "describe"_L1)
        return run.describe();
    return run.show();
}
