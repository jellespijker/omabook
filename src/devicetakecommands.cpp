#include "devicetakecommands.h"

#include <QCommandLineParser>
#include <cstdio>

#include "clioutput.h"
#include "devicetake.h"
#include "library.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

// "3 highlights, a note, read to here, finished": what was taken of a book.
[[nodiscard]] QString whatOf(const DeviceTake::Taken &taken) {
    QStringList said;
    const auto some = [&](int count, const QString &one, const QString &many) {
        if (count == 1)
            said << one;
        else if (count > 1)
            said << many.arg(count);
    };
    some(taken.highlights, u"a highlight"_s, u"%1 highlights"_s);
    some(taken.notes, u"a note"_s, u"%1 notes"_s);
    some(taken.bookmarks, u"a bookmark"_s, u"%1 bookmarks"_s);
    if (taken.place)
        said << u"the place it was read to"_s;
    if (taken.finished)
        said << u"finished"_s;
    return said.join(u", "_s);
}

[[nodiscard]] QString textOf(const DeviceTake::Summary &summary) {
    const QString device = summary.device.isEmpty() ? u"the e-reader"_s : summary.device;
    QStringList lines;
    if (summary.taken.isEmpty())
        lines << u"Nothing new to take from %1."_s.arg(device);
    else
        lines << (summary.dryRun ? u"Would take from %1:"_s : u"Took from %1:"_s).arg(device);
    for (const DeviceTake::Taken &each : summary.taken)
        lines << u"  %1 (%2): %3"_s.arg(each.title).arg(each.book).arg(whatOf(each));
    if (!summary.left.isEmpty())
        lines << u"Not taken:"_s;
    for (const DeviceTake::Left &each : summary.left)
        lines << u"  %1: %2"_s.arg(each.from, each.why.text());
    return lines.join(u'\n');
}

int take(const QCommandLineParser &parser, const QString &folder) {
    const bool json = parser.isSet(u"json"_s);
    Library library(parser.isSet(u"library"_s) ? parser.value(u"library"_s) : Settings().libraryPath());
    library.onBringingUpToDate([](const QString &said) { CliOutput::print(stderr, said); });
    if (QString error; !library.open(&error))
        return CliOutput::fail(error);
    const auto summary = DeviceTake::take(library, folder, parser.isSet(u"dry-run"_s));
    if (!summary)
        return CliOutput::refuse(summary.error(), json);
    if (json)
        CliOutput::printJson(summary->toJson());
    else
        CliOutput::print(stdout, textOf(*summary));
    return 0;
}

} // namespace

int runDeviceCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription(
        u"Take back from an e-reader what was read on it: the highlights, notes and bookmarks made in KOReader or in a "
        "Kobo's own reader, the place each book was read to and whether it was finished. Each is taken once; one removed here since isn't "
        "brought back."_s);
    parser.addHelpOption();
    parser.addOption({u"json"_s, u"Print the result as JSON."_s});
    parser.addOption({u"dry-run"_s, u"Say what would be taken, and change nothing."_s});
    parser.addOption({u"library"_s,
                      u"Use the library in this folder instead of the current one, for this run only (omabook libraries --use "
                      "changes the one in use; add --create to start a new one there)."_s,
                      u"folder"_s});
    parser.addPositionalArgument(u"take"_s, u"What to do: take."_s);
    parser.addPositionalArgument(u"folder"_s, u"The folder the e-reader is mounted at."_s);
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = u"omabook device"_s;
    parser.process(rest);
    const QStringList given = parser.positionalArguments();
    if (given.size() != 2 || given.first() != u"take"_s) {
        CliOutput::print(stderr, parser.helpText().trimmed());
        return 1;
    }
    return take(parser, given.at(1));
}
