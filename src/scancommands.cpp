#include "scancommands.h"

#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <algorithm>
#include <cstdio>
#include <expected>
#include <memory>
#include <vector>

#include "barcodereader.h"
#include "clioutput.h"
#include "graph.h"
#include "library.h"
#include "numberoptions.h"
#include "scanpipeline.h"
#include "scanprint.h"
#include "scans.h"
#include "scansettlecommands.h"
#include "settings.h"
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
// photo, or once for each, in their order; an empty one for a photo of none.
[[nodiscard]] std::expected<QStringList, QString> spotsOf(const Library &library, const QStringList &said, qsizetype photos) {
    if (said.size() > 1 && said.size() != photos)
        return std::unexpected(u"Say one --spot for all the photos, or one for each of them (%1), in their order."_s.arg(photos));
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
    if (spots.size() == 1)
        return QStringList(photos, spots.first());
    return spots;
}

// omabook scan start <photo>... [--spot <spot>]...: every photo is let in before the library is touched.
int start(const QCommandLineParser &parser, const QStringList &files) {
    if (files.isEmpty())
        return fail(u"Say which photos: omabook scan start <photo>... [--spot <spot>]"_s);
    std::vector<ScanPhoto> photos;
    for (const QString &file : files) {
        auto photo = ScanPhoto::admit(file);
        if (!photo)
            return fail(photo.error().text());
        photos.push_back(std::move(*photo));
    }
    const auto library = openLibrary(parser);
    if (!library)
        return fail(library.error());
    const auto spots = spotsOf(**library, parser.values("spot"), std::ssize(photos));
    if (!spots)
        return fail(spots.error());
    const auto ran = ScanPipeline::run(**library, photos, BarcodeReader::read, {}, *spots);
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

} // namespace

int runScanCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription(
        "Read photos of books for their barcodes. start: each ISBN read off a back cover is looked up with the metadata plugins that "
        "are on, and one a catalog knows becomes a paper copy, of the book when the library has it already, else of a new book in no "
        "collection; any other waits as a finding. Barcodes that are no book's are passed over. The photos are kept with the scan, "
        "made smaller and without what the camera wrote in them (where and when they were taken). With --spot, a photo shows that "
        "spot: the copies it adds stand there, and scanning it again adds no second copy. A book seen there that has a copy there "
        "already gains none (that copy gains the ISBN read when it had none, and a copy that stood in no spot stands there); the "
        "same book twice in one photo is two copies; photos of one spot may overlap, and each copy is counted once; a book whose "
        "copies stand elsewhere waits as moved, or a second copy; the copies there that were not seen are listed, and left where "
        "they are. list: the scans there are. "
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
                      "photos, or once for each, in their order; an empty one for a photo of no spot.",
                      "spot"});
    ScanSettleCommands::addOptions(parser);
    parser.addPositionalArgument("what", "start, list, show, findings, correct, moved, second, dismiss or close.",
                                 "start <photo>... | list | show <scan> | findings <scan> | correct <finding> | "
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
    if (const auto settled = ScanSettleCommands::run(parser, words))
        return *settled;
    print(stderr, parser.helpText().trimmed());
    return 1;
}
