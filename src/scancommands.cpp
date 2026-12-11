#include "scancommands.h"

#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <algorithm>
#include <cstdio>
#include <expected>
#include <memory>

#include "airegistry.h"
#include "barcodereader.h"
#include "clioutput.h"
#include "graph.h"
#include "library.h"
#include "numberoptions.h"
#include "scanfiles.h"
#include "scanpipeline.h"
#include "scanprint.h"
#include "scans.h"
#include "scansettlecommands.h"
#include "scanshelves.h"
#include "settings.h"
#include "spinereader.h"
#include "spots.h"

using namespace Qt::StringLiterals;
using CliOutput::fail;
using CliOutput::print;
using CliOutput::printJson;
using ScanPrint::count;
using ScanPrint::say;
using ScanPrint::summary;

namespace {

using Scans::Finding;

[[nodiscard]] std::expected<std::unique_ptr<Library>, QString> openLibrary(const QCommandLineParser &parser) {
    auto library = std::make_unique<Library>(parser.isSet("library") ? parser.value("library") : Settings().libraryPath());
    library->onBringingUpToDate([](const QString &said) { print(stderr, said); });
    QString error;
    if (!library->open(&error))
        return std::unexpected(error);
    return library;
}

// The spot each photo shows, by its id, as --spot names them: once for every
// file, or once for each, in their order; an empty one for a file of none.
// Every frame taken of a video shows the video's (#387).
[[nodiscard]] std::expected<QStringList, QString> spotsOf(const Library &library, const QStringList &said, const QList<qsizetype> &files,
                                                          qsizetype given) {
    if (said.size() > 1 && said.size() != given)
        return std::unexpected(u"Say one --spot for all the photos and videos, or one for each of them (%1), in their order."_s.arg(given));
    const SpotTree tree(library);
    QStringList spots;
    for (const QString &words : said) {
        if (words.trimmed().isEmpty()) {
            spots << QString();
            continue;
        }
        const auto spot = tree.find(words);
        if (!spot)
            return std::unexpected(spot.error().text());
        spots << spot->id;
    }
    QStringList each;
    for (const qsizetype file : files)
        each << (spots.size() == 1 ? spots.first() : spots.value(file));
    return each;
}

// omabook scan start <photo or video>... [--spot <spot>]... [--spines]: every
// photo, and every frame taken of a video (#387), is let in before the
// library is touched, and spines are read only where a provider may see
// them, which is asked first.
int start(const QCommandLineParser &parser, const QStringList &files) {
    if (files.isEmpty())
        return fail(u"Say which photos or videos: omabook scan start <photo or video>... [--spot <spot>] [--spines]"_s);
    const Settings settings;
    if (parser.isSet("spines"))
        if (const auto route = AiRegistry::seeing(settings); !route)
            return fail(route.error().text());
    const auto pictures = ScanFiles::admit(files);
    if (!pictures)
        return fail(pictures.error().text());
    const auto library = openLibrary(parser);
    if (!library)
        return fail(library.error());
    const auto spots = spotsOf(**library, parser.values("spot"), pictures->files, files.size());
    if (!spots)
        return fail(spots.error());
    const Scans::Reader reader = parser.isSet("spines") ? SpineReader::with(settings) : Scans::Reader(BarcodeReader::read);
    const auto ran = ScanPipeline::run(**library, pictures->photos, reader, {}, *spots, pictures->takes);
    if (!ran)
        return fail(ran.error().text());
    for (const QString &problem : ran->problems)
        print(stderr, problem);
    // How each book that gained a copy is held, as the graph says it.
    QSet<qint64> books;
    for (const Finding &finding : ran->scan.findings)
        if (const qint64 book = Scans::bookOf(**library, finding); book > 0 && !books.contains(book)) {
            books.insert(book);
            Graph(**library).bookNode(book);
        }
    say(**library, ran->scan, parser.isSet("json"), &ran->notSeen);
    return 0;
}

int list(const QCommandLineParser &parser) {
    const auto library = openLibrary(parser);
    if (!library)
        return fail(library.error());
    QJsonArray scans;
    for (const Scans::Scan &scan : Scans::all(**library)) {
        scans << QJsonObject{{"id", scan.id},
                             {"started", scan.started},
                             {"open", scan.open()},
                             {"photos", scan.photos.size()},
                             {"findings", scan.findings.size()},
                             {"added", count(scan, Finding::State::Added)},
                             {"waiting", count(scan, Finding::State::Waiting)},
                             {"dismissed", count(scan, Finding::State::Dismissed)},
                             {"seen", count(scan, Finding::State::Seen)},
                             {"same", count(scan, Finding::State::Same)}};
        if (!parser.isSet("json"))
            print(stdout, summary(scan));
    }
    if (parser.isSet("json"))
        printJson(QJsonObject{{"scans", scans}});
    return 0;
}

int show(const QCommandLineParser &parser, const QStringList &words) {
    if (words.size() != 1)
        return fail(u"Say which scan: omabook scan show <scan> (omabook scan list has their numbers)."_s);
    if (const auto why = Numbers::notNumbers({words.first()}))
        return fail(*why);
    const auto library = openLibrary(parser);
    if (!library)
        return fail(library.error());
    const auto scan = Scans::scan(**library, words.first().toLongLong());
    if (!scan)
        return fail(Failure(Failure::Code::NoSuchScan, {words.first()}).text());
    say(**library, *scan, parser.isSet("json"));
    return 0;
}

// omabook scan shelf <finding> [--name <name>]: the shelf the finding was seen on becomes a spot (#385).
int shelf(const QCommandLineParser &parser, const QStringList &words) {
    if (words.size() != 1)
        return fail(u"Say which shelf, by a finding on it: omabook scan shelf <finding> [--name <name>] (omabook scan show lists "
                    "the shelves)."_s);
    if (const auto why = Numbers::notNumbers({words.first()}))
        return fail(*why);
    const auto library = openLibrary(parser);
    if (!library)
        return fail(library.error());
    const qint64 finding = words.first().toLongLong();
    QString name = parser.value("name");
    if (!parser.isSet("name")) {
        // "Shelf 2", by its place from the top of the photo.
        const auto seen = Scans::finding(**library, finding);
        const auto scan = seen ? Scans::scan(**library, seen->scan) : std::nullopt;
        for (const ScanShelves::Shelf &one : scan ? ScanShelves::of(*scan) : QList<ScanShelves::Shelf>())
            if (one.findings.contains(finding))
                name = u"Shelf %1"_s.arg(one.number);
    }
    const auto spot = ScanShelves::make(**library, finding, name);
    if (!spot)
        return fail(spot.error().text());
    const SpotTree spots(**library);
    if (parser.isSet("json"))
        printJson(QJsonObject{{"spot", spot->toJson()}, {"path", spots.pathText(spot->id)}});
    else
        print(stdout, u"%1\t%2"_s.arg(spot->id, spots.pathText(spot->id)));
    return 0;
}

} // namespace

int runScanCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription(
        "Read photos of books for their barcodes, or with --spines for the titles on their spines. start: each ISBN read off a back "
        "cover is looked up with the metadata plugins that "
        "are on, and one a catalog knows becomes a paper copy, of the book when the library has it already, else of a new book in no "
        "collection; any other waits as a finding. Barcodes that are no book's are passed over. The photos are kept with the scan, "
        "made smaller and without what the camera wrote in them (where and when they were taken). A video panned along a cabinet "
        "may be given too, read with ffmpeg: a few sharp frames of it are read as photos, far enough apart that the shelf moved, "
        "and only those are kept; a book seen in several of them is counted once. With --spot, a photo shows that "
        "spot: the copies it adds stand there, and scanning it again adds no second copy. A book seen there that has a copy there "
        "already gains none (that copy gains the ISBN read when it had none, and a copy that stood in no spot stands there); the "
        "same book twice in one photo is two copies; photos of one spot may overlap, and each copy is counted once; a book whose "
        "copies stand elsewhere waits as moved, or a second copy; the copies there that were not seen are listed, and left where "
        "they are. With --spines, a model that sees pictures reads the spines (the provider chosen for seeing pictures: your own "
        "AI server unless you allowed a hosted one for it): a title read whole is the library's book of that title and author "
        "when it has one, which gains a copy and keeps its details, else a new book with the title and author as printed, in no "
        "collection; a catalog adds only a description, cover and language, and only when exactly one work it knows agrees with "
        "both; a spine with no title read, or part of one, waits. The shelves seen are listed, and made a spot only when asked: "
        "shelf: the shelf a finding was seen on becomes a spot (--name, else \"Shelf 2\" by its place from the top) inside the "
        "photo's spot, and the copies seen on it stand there. list: the scans there are. "
        "show: a scan's photos, its findings and the books that came from it. A scan is open for as long as a finding waits, "
        "also on another day. findings: a scan's findings, all or those of one --state. correct: says what a waiting finding is, "
        "by its --isbn or its --title; a lookup that is sure adds the paper copy, and otherwise the finding waits on and says "
        "why. moved: says the copy elsewhere of a finding that waits as moved, or a second copy, now stands in the photo's spot. "
        "second: says such a finding is a second copy, added in that spot. dismiss: says waiting findings are nothing to add. "
        "close: dismisses whatever still waits; the scan is kept.");
    parser.addHelpOption();
    parser.addOption({"json", "Print the result as JSON."});
    parser.addOption({"library",
                      "Use the library in this folder instead of the current one, for this run only "
                      "(omabook libraries --use changes the one in use).",
                      "folder"});
    parser.addOption({"spot",
                      "start: the spot the photos show, as omabook spots names it (its path, or the end of one): once for all the "
                      "photos and videos, or once for each, in their order; an empty one for a photo of no spot. Every frame "
                      "of a video shows its spot.",
                      "spot"});
    parser.addOption({"spines", "start: read the titles and authors on the books' spines with the model chosen for seeing pictures, in "
                                "place of barcodes."});
    parser.addOption({"name", "shelf: the spot's name; else \"Shelf\" and the shelf's place from the top of the photo.", "name"});
    ScanSettleCommands::addOptions(parser);
    parser.addPositionalArgument("what", "start, list, show, shelf, findings, correct, moved, second, dismiss or close.",
                                 "start <photo or video>... | list | show <scan> | shelf <finding> | findings <scan> | correct <finding> | "
                                 "moved <finding>... | second <finding>... | dismiss <finding>... | close <scan>");
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = "omabook scan";
    parser.process(rest);
    const QStringList words = parser.positionalArguments();
    const QString what = words.value(0);
    if (what == "start"_L1)
        return start(parser, words.mid(1));
    if (what == "list"_L1 && words.size() == 1)
        return list(parser);
    if (what == "show"_L1)
        return show(parser, words.mid(1));
    if (what == "shelf"_L1)
        return shelf(parser, words.mid(1));
    if (const auto settled = ScanSettleCommands::run(parser, words))
        return *settled;
    print(stderr, parser.helpText().trimmed());
    return 1;
}
