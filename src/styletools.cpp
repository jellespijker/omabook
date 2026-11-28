#include "mcp.h"

// The tools of `omabook graph style` (#176): each names the command, which
// does the work and prints JSON.

namespace {

using namespace Mcp;
using namespace Qt::StringLiterals;

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered = [] {
    const QJsonObject book = integer("The book's number.", 1);
    registerTool({"style_book", "A book's style",
                  "How a book is written, as far as the user has read it and no further: under \"measures\" (counted from its words, "
                  "no AI) words and sentences, sentence_length (mean, median, p90, histogram), paragraph_length, dialogue_share, "
                  "scene_share, point_of_view (first, second, third-close, third-distant), tense (past, present, mixed), vocabulary "
                  "(variety: different words per hundred, as a share), reading_level (LIX and its band) and chapter_words; under "
                  "\"described\" (only where style_describe was run) tone, voice, tropes, pace, turns and per chapter its tension "
                  "(0 to 10), pace, turn and the same. \"begun\" false for a book not begun, of which nothing is told. It tells "
                  "technique only: no names, quotations or plot.",
                  schema({{"book", book}}, {"book"}), ReadOnly, [](const QJsonObject &arguments) {
                      return command({u"graph"_s, u"style"_s, QString::number(arguments.value("book").toInteger())});
                  }});
    registerTool({"style_author", "An author's style",
                  "How an author writes: the profiles of their books (style_book's) put together, each as far as the user has read "
                  "it, with each book's own under \"books\". Of the books of one top-level collection (a tenant of the graph).",
                  schema({{"author", string("The author's name, as the books have it.")},
                          {"collection", string("The top-level collection (or \"unfiled\"), where the library has several.")}},
                         {"author"}),
                  ReadOnly, [](const QJsonObject &arguments) {
                      const QString author = arguments.value("author").toString();
                      // No name starts as an option does.
                      if (author.startsWith(u'-'))
                          return Result::fail(u"There are no books of an author called \"%1\"."_s.arg(author));
                      QStringList asked{u"graph"_s, u"style"_s, u"author"_s, author};
                      if (const QString collection = arguments.value("collection").toString(); !collection.isEmpty())
                          asked << u"--collection"_s << collection;
                      return command(asked);
                  }});
    registerTool(
        {"style_describe", "Describe a book's style",
         "Has the model for quick work describe the tone, voice, tension, pace, turns and tropes of the chapters the user "
         "has read and that aren't described yet, and keeps it in the book's graph. Their text is sent to that model. "
         "\"whole\" describes the whole book, read or not.",
         schema({{"book", book}, {"whole", boolean("The whole book, read or not.")}, {"again", boolean("Describe anew.")}}, {"book"}),
         Changes, [](const QJsonObject &arguments) {
             QStringList asked{u"graph"_s, u"style"_s, u"describe"_s, QString::number(arguments.value("book").toInteger())};
             if (arguments.value("whole").toBool())
                 asked << u"--all"_s;
             if (arguments.value("again").toBool())
                 asked << u"--again"_s;
             return command(asked);
         }});
    return true;
}();

} // namespace
