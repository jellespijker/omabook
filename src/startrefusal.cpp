#include "startrefusal.h"

#include <QFileInfo>
#include <QUrl>
#include <algorithm>
#include <print>

#include "booklink.h"
#include "failure.h"

namespace {

// What isn't a command is the window's, whose one word is a book: the word
// that is none (no file, no book's number, no link to one), if there is one.
std::optional<QString> unknownWord(const QStringList &given) {
    static const QStringList valued{"--library", "--screenshot", "--screenshot-view", "--look-up", "--model"};
    qsizetype at = given.value(1) == "open" ? 2 : 1;
    while (at < given.size() && given.at(at).startsWith('-'))
        at += valued.contains(given.at(at)) ? 2 : 1;
    QString word = given.value(at);
    bool number = false;
    word.toLongLong(&number);
    const bool link = BookLink::parse(word) || QUrl(word).isLocalFile();
    if (word.isEmpty() || number || link || QFileInfo::exists(word))
        return std::nullopt;
    return word;
}

} // namespace

std::optional<QString> startRefusal(const QStringList &given, bool command) {
    const auto unnamed = [](const QString &option, const QString &value) { return option == "--library" && value.isEmpty(); };
    if (given.contains("--library=") || std::ranges::adjacent_find(given, unnamed) != given.end())
        return "--library needs a folder.";
    if (const auto word = command ? std::nullopt : unknownWord(given)) {
        // Asked to open it, or written as a file is: it is the file that is missing (#241).
        if (given.value(1) == "open" || word->contains('/') || !QFileInfo(*word).suffix().isEmpty())
            return Failure(Failure::Code::NoSuchFile, {*word}).english();
        return "\"" + *word + "\" is not a command, a book file, a book's number or a link to one. Run omabook for the commands.";
    }
    return std::nullopt;
}

bool refusedStart(const QStringList &given, bool command) {
    const auto why = startRefusal(given, command);
    if (why)
        std::println(stderr, "omabook: {}", why->toStdString());
    return why.has_value();
}
