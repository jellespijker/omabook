#include "synccommands.h"

#include <QCommandLineParser>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <algorithm>
#include <cstdio>
#include <expected>
#include <memory>
#include <optional>
#include <print>

#include "hubremote.h"
#include "library.h"
#include "librarymigrations.h"
#include "pluginfiles.h"
#include "pluginfilesync.h"
#include "pluginprivacy.h"
#include "remote.h"
#include "scanphotosync.h"
#include "scriptplugins.h"
#include "settings.h"
#include "sync.h"
#include "syncidentity.h"
#include "synclog.h"
#include "syncplan.h"

namespace {

void printLine(FILE *stream, const QString &text) {
    std::println(stream, "{}", qPrintable(text));
    fflush(stream);
}

int failLine(const QString &why) {
    printLine(stderr, why);
    return 1;
}

void printJsonObject(const QJsonObject &object) {
    printLine(stdout, QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Indented)).trimmed());
}

void addCommonOptions(QCommandLineParser &parser, const QString &description) {
    parser.setApplicationDescription(description);
    parser.addHelpOption();
    parser.addOption({"json", "Print the result as JSON."});
    parser.addOption({"library",
                      "Use the library in this folder instead of the current one, for this run only "
                      "(omabook libraries --use changes the one in use).",
                      "folder"});
}

bool parseArguments(QCommandLineParser &parser, const QString &name, const QStringList &arguments, int atMost) {
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = "omabook " + name;
    parser.process(rest);
    if (parser.positionalArguments().size() <= atMost)
        return true;
    printLine(stderr, parser.helpText().trimmed());
    return false;
}

[[nodiscard]] std::expected<std::unique_ptr<Library>, QString> openCliLibrary(const QCommandLineParser &parser) {
    auto library = std::make_unique<Library>(parser.isSet("library") ? parser.value("library") : Settings().libraryPath());
    library->onBringingUpToDate(LibraryMigrations::sayOnStandardError);
    QString error;
    if (!library->open(&error))
        return std::unexpected(error);
    return library;
}

[[nodiscard]] std::expected<SyncOptions, QString> parseSyncOptions(const QCommandLineParser &parser) {
    SyncOptions options;
    options.dryRun = parser.isSet("dry-run");
    options.pair = parser.isSet("pair");
    options.createThere = parser.isSet("create");
    options.acceptRenames = parser.isSet("accept-renames");
    options.unlink = parser.values("unlink");
    options.accept = parser.values("accept");
    const QString details = parser.value("details").toLower();
    if (details == "mine")
        options.details = SyncOptions::Details::Mine;
    else if (details == "theirs")
        options.details = SyncOptions::Details::Theirs;
    else if (parser.isSet("details"))
        return std::unexpected(QStringLiteral("--details is mine or theirs."));
    return options;
}

void printSection(const QString &what, const QStringList &titles) {
    if (titles.isEmpty())
        return;
    printLine(stdout, QString("%1 (%2):").arg(what).arg(titles.size()));
    for (const QString &title : titles)
        printLine(stdout, "  " + title);
}

// The books the two stay different by: removed on one side, and kept on the other for what happened to them there (#290).
void printKept(const SyncSummary &summary, const QString &host) {
    printSection("Kept here only: removed on " + host + ", but changed or added here since", summary.titles.keptHere);
    printSection("Kept on " + host + " only: removed here, but changed or added there since", summary.titles.keptThere);
}

// What a dry run counts and names no book of: bookmarks and highlights, and collections (#293).
void printCounted(const SyncSummary &summary, const QString &host) {
    for (const auto &[what, count] : {std::pair{QString("Bookmarks and highlights updated here"), summary.annotationsTaken},
                                      std::pair{"Bookmarks and highlights updated on " + host, summary.annotationsSent},
                                      std::pair{QString("Collections updated here"), summary.collectionsTaken},
                                      std::pair{"Collections updated on " + host, summary.collectionsSent}})
        if (count > 0)
            printLine(stdout, QString("%1: %2").arg(what).arg(count));
}

void printDryRun(const SyncSummary &summary, const QString &host) {
    printLine(stdout, QString("A dry run: nothing was changed, here or on %1. A sync would do this:").arg(host));
    const SyncSummary::Titles &titles = summary.titles;
    printSection("Received here", titles.received);
    printSection("Sent to " + host, titles.sent);
    printSection("Details taken here", titles.detailsTaken);
    printSection("Details given to " + host, titles.detailsSent);
    printSection("Reading places taken here", titles.placesTaken);
    printSection("Reading places given to " + host, titles.placesSent);
    printSection("Shelf, stars or finished day taken here", titles.readingTaken);
    printSection("Shelf, stars or finished day given to " + host, titles.readingSent);
    printSection("Removed here, to the trash", titles.removedHere);
    printSection("Removed on " + host + ", to the trash", titles.removedThere);
    printKept(summary, host);
    printSection("Details that differ, with no time to say which are newer", titles.detailsUndecided);
    printSection("Renamed here", titles.renamedHere);
    printSection("Renamed on " + host, titles.renamedThere);
    printCounted(summary, host);
    const int total = summary.received + summary.sent + summary.detailsTaken + summary.detailsSent + summary.placesTaken
                      + summary.placesSent + summary.readingTaken + summary.readingSent + summary.removedHere + summary.removedThere
                      + summary.detailsUndecided + summary.renamedHere + summary.renamedThere + summary.keptHere + summary.keptThere
                      + summary.annotationsTaken + summary.annotationsSent + summary.collectionsTaken + summary.collectionsSent;
    if (total == 0)
        printLine(stdout, "Nothing: both libraries are in step.");
}

void printPlainSummary(const SyncSummary &summary, const QString &host) {
    printLine(stdout, QString("%1 received, %2 sent, %3 reading places updated, %4 details updated, %5 removed here, %6 removed on %7, "
                              "%8 graph changes taken, %9 graph changes sent, %10 bookmarks and highlights updated")
                          .arg(summary.received)
                          .arg(summary.sent)
                          .arg(summary.placesTaken + summary.placesSent)
                          .arg(summary.detailsTaken + summary.detailsSent)
                          .arg(summary.removedHere)
                          .arg(summary.removedThere)
                          .arg(host)
                          .arg(summary.graphTaken)
                          .arg(summary.graphSent)
                          .arg(summary.annotationsTaken + summary.annotationsSent));
    if (summary.collectionsTaken + summary.collectionsSent > 0)
        printLine(stdout, QString("%1 collections updated").arg(summary.collectionsTaken + summary.collectionsSent));
    if (summary.pluginFilesTaken + summary.pluginFilesSent > 0)
        printLine(stdout, QString("%1 files of plugins received, %2 sent").arg(summary.pluginFilesTaken).arg(summary.pluginFilesSent));
    if (summary.pluginFilesHeld > 0)
        printLine(stdout, QString("%1 files of plugins stay where they are: over the %2 MB a file, or the %3 MB a plugin, that travel")
                              .arg(summary.pluginFilesHeld)
                              .arg(PluginFiles::maxFileBytes / (qint64{1024} * 1024))
                              .arg(PluginFiles::maxPluginBytes / (qint64{1024} * 1024)));
}

int printSyncStatus(const QCommandLineParser &parser, const Library &library, const QString &computer) {
    const bool ssh = !QStandardPaths::findExecutable("ssh").isEmpty();
    if (parser.isSet("json"))
        printJsonObject(QJsonObject{{"computer", computer},
                                    {"configured", !computer.isEmpty()},
                                    {"ssh_installed", ssh},
                                    {"library", library.root()},
                                    {"books", library.books().size()}});
    else
        printLine(stdout, computer.isEmpty() ? QString("No computer to sync with is named in the settings.")
                                             : QString("Syncs with %1%2").arg(computer, ssh ? "" : " (ssh is not installed)"));
    return 0;
}

// The renames a sync left for want of consent, and the books it keeps apart (#158).
void printKeptApart(const SyncSummary &summary, const QString &host, const QString &computer) {
    if (!summary.dryRun) {
        printSection("Renamed here", summary.titles.renamedHere);
        printSection("Renamed on " + host, summary.titles.renamedThere);
    }
    if (summary.renamesHeld > 0)
        printLine(stdout, QString("%1 paired by an identifier, not by its id, and a sync never renames such a book by itself, so "
                                  "it was left as it is. To rename: omabook sync %2 --accept-renames (the newer name wins), or "
                                  "--details mine or --details theirs; add --dry-run to see first.")
                              .arg(summary.renamesHeld == 1 ? QString("1 book is") : QString("%1 books are").arg(summary.renamesHeld))
                              .arg(computer));
    // A rename may be of a wrong link an older Omabook made that its titles then can't show (#160).
    if (!summary.titles.renamedHere.isEmpty() || !summary.titles.renamedThere.isEmpty())
        printLine(stdout, QString("If a rename is of two different books an older Omabook took for one: omabook sync %1 --unlink "
                                  "\"<title>\" keeps them apart from now on.")
                              .arg(computer));
    printSection("Kept apart: they share an identifier, or were linked by an older Omabook, but are not one book", summary.titles.apart);
    printSection(summary.dryRun ? "Would be unlinked" : "Unlinked, and kept apart from now on", summary.titles.unlinked);
    printSection(summary.dryRun ? "Identifiers that would be removed, as they are of a book kept apart"
                                : "Identifiers removed, as they are of a book kept apart",
                 summary.titles.identifiersRemoved);
    printSection("Identifiers kept, shared with a book kept apart: whose they are can't be told", summary.titles.identifiersKept);
}

// The titles `--unlink` was given that named no link to unlink (#160).
[[nodiscard]] QStringList unlinkedNothing(const SyncOptions &options, const SyncSummary &summary) {
    QStringList none;
    for (const QString &title : options.unlink)
        if (std::ranges::none_of(summary.titles.unlinked,
                                 [&](const QString &pair) { return pair.contains(title.trimmed(), Qt::CaseInsensitive); }))
            none << title;
    return none;
}

// What a sync found of the other side: an Omabook there from before the
// sync guard, which makes no plan (#211), and a computer renamed (#215).
void printTheOtherSide(const SyncSummary &summary, const QString &host) {
    if (summary.uncheckedThere)
        printLine(stdout, QString("Omabook on %1 is older than the sync guard and says nothing of what a sync changes there, so "
                                  "what this sync %2 there was not checked. Update Omabook on %1.")
                              .arg(host, summary.dryRun ? QString("would do") : QString("did")));
    for (const QString &renamed : summary.computersRenamed)
        printLine(stdout, renamed);
}

int printSyncResult(const SyncSummary &summary, const QString &computer, bool json) {
    const QString host = Remote(computer).host();
    if (json)
        printJsonObject(summary.toJson());
    else if (summary.dryRun)
        printDryRun(summary, host);
    else
        printPlainSummary(summary, host);
    if (summary.detailsUndecided > 0 && !json)
        printLine(stdout,
                  QString("%1 other details on %2, and neither side knows which are newer, so they were left "
                          "as they are. To settle them: omabook sync %3 --details mine (keep this computer's) or "
                          "--details theirs (take %2's); add --dry-run to see first.")
                      .arg(summary.detailsUndecided == 1 ? QString("1 book has") : QString("%1 books have").arg(summary.detailsUndecided))
                      .arg(host, computer));
    if (!json && !summary.dryRun)
        printKept(summary, host);
    if (!json)
        printKeptApart(summary, host, computer);
    if (!json) {
        printSection(summary.dryRun ? "A sync would be refused for these, unless accepted (--accept \"<title>\")"
                                    : "Accepted, though they break what a sync must never do",
                     summary.breaches);
        printSection("Not as the sync announced", summary.unannounced);
        printTheOtherSide(summary, host);
    }
    for (const QString &problem : summary.problems)
        printLine(stderr, problem);
    return summary.problems.isEmpty() && summary.unannounced.isEmpty() ? 0 : 1;
}

int answerReplication(const QCommandLineParser &parser) {
    QFile file(parser.value("replicate"));
    if (!file.open(QIODevice::ReadOnly))
        return failLine(parser.value("replicate") + " can't be read.");
    const QJsonObject request = QJsonDocument::fromJson(file.readAll()).object();
    const auto library = openCliLibrary(parser);
    if (!library)
        return failLine(library.error());
    // The log asked for carries what this computer's plugins keep private, or doesn't go: the books may go on
    // from the computer that asks to a hub with observers (#335).
    if (!request.value("dry_run").toBool())
        if (const auto said = PluginPrivacy::record(**library, ScriptPlugins::defaultFolder()); !said)
            return failLine(said.error().text());
    printJsonObject(SyncLog::answer(**library, request));
    return 0;
}

// What omabook sync asks of this computer before anything else (#209):
// whether the library this file introduces may sync with this one; why not, as "refused", and
// the name it went by here, renamed since, as "renamed" (#215).
int answerIdentity(const QCommandLineParser &parser) {
    QFile file(parser.value("identity"));
    if (!file.open(QIODevice::ReadOnly))
        return failLine(parser.value("identity") + " can't be read.");
    const QJsonObject theirs = QJsonDocument::fromJson(file.readAll()).object();
    const auto library = openCliLibrary(parser);
    if (!library)
        return failLine(library.error());
    printJsonObject(SyncIdentity::answer(**library, theirs));
    return 0;
}

// What omabook sync asks of this computer for the files of plugins' data/
// folders (PluginFileSync): what they hold, or to take those in a request.
int answerPluginFiles(const QCommandLineParser &parser) {
    const auto library = openCliLibrary(parser);
    if (!library)
        return failLine(library.error());
    if (!parser.isSet("take-plugin-files")) {
        printJsonObject(PluginFileSync::survey(**library));
        return 0;
    }
    QFile file(parser.value("take-plugin-files"));
    if (!file.open(QIODevice::ReadOnly))
        return failLine(parser.value("take-plugin-files") + " can't be read.");
    printJsonObject(PluginFileSync::take(**library, QJsonDocument::fromJson(file.readAll()).object()));
    return 0;
}

// What omabook sync asks of this computer for the photos of the scans
// (ScanPhotoSync): which it holds and lacks, or to take those in a request.
int answerScanPhotos(const QCommandLineParser &parser) {
    const auto library = openCliLibrary(parser);
    if (!library)
        return failLine(library.error());
    if (!parser.isSet("take-scan-photos")) {
        printJsonObject(ScanPhotoSync::survey(**library));
        return 0;
    }
    QFile file(parser.value("take-scan-photos"));
    if (!file.open(QIODevice::ReadOnly))
        return failLine(parser.value("take-scan-photos") + " can't be read.");
    printJsonObject(ScanPhotoSync::take(**library, QJsonDocument::fromJson(file.readAll()).object()));
    return 0;
}

// The answer to what the other side of a sync asks of this computer, when it
// asks something (addAskedOptions).
[[nodiscard]] std::optional<int> answerAsked(const QCommandLineParser &parser) {
    if (parser.isSet("replicate"))
        return answerReplication(parser);
    if (parser.isSet("identity"))
        return answerIdentity(parser);
    if (parser.isSet("plugin-files") || parser.isSet("take-plugin-files"))
        return answerPluginFiles(parser);
    if (parser.isSet("scan-photos") || parser.isSet("take-scan-photos"))
        return answerScanPhotos(parser);
    return std::nullopt;
}

// What the other side of a sync is asked (`omabook sync --replicate` and the
// rest), and --pair for a library a hub's isn't paired with yet (#214).
void addAskedOptions(QCommandLineParser &parser) {
    parser.addOption({"pair",
                      "With a hub: pair this library with the hub's library, which other computers' libraries are paired with "
                      "and this one isn't yet, and sync them. Once is enough; a library new on the hub is paired by its first sync."});
    parser.addOption({"replicate",
                      "What omabook sync asks of this computer from the other one: take in the change log's operations in "
                      "this file, and print the ones the other computer lacks.",
                      "file"});
    parser.addOption({"identity",
                      "What omabook sync asks of this computer first: whether the library this file introduces may sync with this one.",
                      "file"});
    parser.addOption({"plugin-files", "What omabook sync asks of this computer: record what plugins' data/ folders hold, and print it."});
    parser.addOption({"take-plugin-files",
                      "What omabook sync asks of this computer: take in the files of plugins' data/ folders this file names.", "file"});
    parser.addOption({"scan-photos", "What omabook sync asks of this computer: which photos of scans it holds, and which it lacks."});
    parser.addOption({"take-scan-photos", "What omabook sync asks of this computer: take in the photos of scans this file names.", "file"});
}

// The moment snapshot taken before the sync wrote here, or why there is none (#291).
void printMoment(const SyncSummary &summary) {
    if (!summary.momentSnapshot.isEmpty())
        printLine(stderr, QString("A moment snapshot of the library was taken first: %1.").arg(summary.momentSnapshot));
    if (!summary.noSnapshot.isEmpty())
        printLine(stderr, "No moment snapshot could be taken first, so this goes on without one: " + summary.noSnapshot);
}

// Why a sync didn't begin, and with --json as JSON too (#214).
int failSync(const QString &why, bool json) {
    if (json)
        printJsonObject({{"error", why}});
    return failLine(why);
}

} // namespace

int runManifestCli(const QStringList &arguments) {
    QCommandLineParser parser;
    addCommonOptions(parser, "Print everything the library holds as JSON: each book's details, files with their "
                             "hashes, cover and reading place. This is what omabook sync reads from the other computer.");
    parser.addOption({"log", "For an Omabook that speaks the change log: say so, and leave out what the log carries "
                             "(all but what names each book, and its files and cover)."});
    parser.addOption({"state", "Only each book as the sync guard compares it before and after a sync, by its id."});
    if (!parseArguments(parser, "manifest", arguments, 0))
        return 1;
    const auto library = openCliLibrary(parser);
    if (!library)
        return failLine(library.error());
    if (parser.isSet("state"))
        printJsonObject(SyncPlan::toJson(SyncPlan::states(**library)));
    else
        printJsonObject(libraryManifest(**library, parser.isSet("log") ? ManifestFor::LogPeer : ManifestFor::OlderPeer));
    return 0;
}

int runSyncCli(const QStringList &arguments) {
    QCommandLineParser parser;
    addCommonOptions(parser,
                     "Bring this library and another computer's in step over ssh: each gets the books it lacks, "
                     "the newer details and the newer reading place win, and a book removed on one side is removed "
                     "on the other too (to the trash), unless it changed there since. A book is the same book on both by its id; one "
                     "never synced before, by a file with the same content, or without a file by its ISBN, Goodreads or Calibre "
                     "id when that names one book on each side and the titles agree. Omabook must be installed on both.");
    parser.addPositionalArgument("computer",
                                 "The other computer as ssh knows it (a Tailscale name works), optionally "
                                 "with its library folder: laptop or laptop:Books. A hub this computer is linked to "
                                 "(omabook hub add) is synced with through its session, and :Books names one of its libraries.",
                                 "<computer[:folder]>");
    parser.addOption({"status", "Only say whether syncing is set up, and with which computer."});
    parser.addOption({"details",
                      "For books whose details differ and no time says which are newer (books from before "
                      "Omabook kept that time): take this computer's (mine) or the other's (theirs).",
                      "mine|theirs"});
    parser.addOption(
        {"accept-renames",
         "Let a book paired by an identifier (not by its id) take the title, authors or ISBN the other "
         "side gives it, the newer winning; without it, or --details, a sync lists such a rename and leaves the book as it is."});
    parser.addOption({"unlink",
                      "Keep apart from now on a book of this title and the book of another title it is paired with, on "
                      "either computer: for two different books an older Omabook took for one. May be given more than once.",
                      "title"});
    parser.addOption({"accept",
                      "Let a sync through that would break what a sync must never do for a book of this title (lose a field, "
                      "an identifier, a book, take another book's name, move a reading place back), as its dry run shows it. "
                      "May be given more than once.",
                      "title"});
    parser.addOption({"dry-run",
                      "Change nothing on either side; list what would be received, sent, updated, renamed and removed on each, and "
                      "what of it a sync would be refused for."});
    parser.addOption({"create", "Start a library where there is none yet: in the folder named on the other computer, and in "
                                "--library's here."});
    addAskedOptions(parser);
    if (!parseArguments(parser, "sync", arguments, 1))
        return 1;
    if (const std::optional<int> answered = answerAsked(parser))
        return *answered;
    const auto options = parseSyncOptions(parser);
    if (!options)
        return failLine(options.error());
    const auto library = openCliLibrary(parser);
    if (!library)
        return failLine(library.error());
    const QString argComputer = parser.positionalArguments().value(0);
    const QString computer = argComputer.isEmpty() ? Settings().syncTarget() : argComputer;
    if (parser.isSet("status"))
        return printSyncStatus(parser, **library, computer);
    if (computer.isEmpty())
        return failLine("Name the computer to sync with, or set one in the settings.");
    const bool json = parser.isSet("json");
    // A hub this computer is linked to is synced with through its session (#188).
    const SyncSummary summary = HubRemote::syncWith(
        **library, computer,
        [json](const QString &title) {
            if (!json)
                printLine(stderr, title);
        },
        *options);
    printMoment(summary);
    if (!summary.error.isEmpty())
        return failSync(summary.error, json);
    const QStringList nothing = unlinkedNothing(*options, summary);
    for (const QString &title : nothing)
        printLine(stderr, QString("No book titled \"%1\" is linked to a book of another title, so nothing was unlinked.").arg(title));
    return std::max(printSyncResult(summary, computer, json), nothing.isEmpty() ? 0 : 1);
}
