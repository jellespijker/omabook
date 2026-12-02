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
#include "papercopies.h"
#include "scanpipeline.h"
#include "scans.h"
#include "settings.h"

using namespace Qt::StringLiterals;
using CliOutput::fail;
using CliOutput::print;
using CliOutput::printJson;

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

// The book a finding's paper copy is of, while the copy is there.
[[nodiscard]] std::optional<Book> bookOf(const Library &library, const Finding &finding) {
    const auto copy = finding.state == Finding::State::Added ? PaperCopies::copy(library, finding.copy) : std::nullopt;
    return copy ? library.book(copy->book) : std::nullopt;
}

// A finding as it is kept, and with it the book its copy is of: "book" and "title".
[[nodiscard]] QJsonObject findingJson(const Library &library, const Finding &finding) {
    QJsonObject object = finding.toJson();
    if (const auto book = bookOf(library, finding)) {
        object.insert("book", book->id);
        object.insert("title", book->meta.title);
    }
    return object;
}

[[nodiscard]] QJsonObject scanJson(const Library &library, const Scans::Scan &scan) {
    QJsonObject object = scan.toJson();
    QJsonArray findings;
    for (const Finding &finding : scan.findings)
        findings << findingJson(library, finding);
    object.insert("findings", findings);
    return object;
}

[[nodiscard]] qsizetype count(const Scans::Scan &scan, Finding::State state) {
    return std::ranges::count(scan.findings, state, &Finding::state);
}

// "Scan 3: 2 photos, 5 added, 1 waiting".
[[nodiscard]] QString summary(const Scans::Scan &scan) {
    return u"Scan %1: %2, %3 added, %4 waiting"_s.arg(scan.id)
        .arg(scan.photos.size() == 1 ? u"1 photo"_s : u"%1 photos"_s.arg(scan.photos.size()))
        .arg(count(scan, Finding::State::Added))
        .arg(count(scan, Finding::State::Waiting));
}

// What became of a finding, in a few words.
[[nodiscard]] QString became(const Library &library, const Finding &finding) {
    switch (finding.state) {
    case Finding::State::Added:
        if (const auto book = bookOf(library, finding))
            return u"paper copy %1 of book %2\t%3"_s.arg(finding.copy).arg(book->id).arg(book->meta.title);
        return u"paper copy %1, since removed"_s.arg(finding.copy);
    case Finding::State::Waiting:
        return finding.why == Finding::Why::NotLookedUp ? u"no catalog could be asked"_s : u"no catalog that is on knows it"_s;
    case Finding::State::Dismissed:
        break;
    }
    return {};
}

void say(const Library &library, const Scans::Scan &scan, bool json) {
    if (json) {
        printJson(scanJson(library, scan));
        return;
    }
    print(stdout, summary(scan));
    for (const Finding &finding : scan.findings)
        print(stdout, u"%1\t%2\t%3\t%4"_s.arg(finding.id)
                          .arg(finding.toJson().value("state").toString(), Scans::readJson(finding.read).value("isbn").toString(),
                               became(library, finding)));
}

// omabook scan start <photo>...: every photo is let in before the library is touched.
int start(const QCommandLineParser &parser, const QStringList &files) {
    if (files.isEmpty())
        return fail(u"Say which photos: omabook scan start <photo>..."_s);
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
    const auto ran = ScanPipeline::run(**library, photos, BarcodeReader::read);
    if (!ran)
        return fail(ran.error().text());
    for (const QString &problem : ran->problems)
        print(stderr, problem);
    // How each book that gained a copy is held, as the graph says it.
    QSet<qint64> books;
    for (const Finding &finding : ran->scan.findings)
        if (const auto book = bookOf(**library, finding); book && !books.contains(book->id)) {
            books.insert(book->id);
            Graph(**library).bookNode(book->id);
        }
    say(**library, ran->scan, parser.isSet("json"));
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
                             {"waiting", count(scan, Finding::State::Waiting)}};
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
        return fail(u"There is no scan %1 in the library."_s.arg(words.first()));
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
        "made smaller and without what the camera wrote in them (where and when they were taken). list: the scans there are. "
        "show: a scan's photos and findings.");
    parser.addHelpOption();
    parser.addOption({"json", "Print the result as JSON."});
    parser.addOption({"library",
                      "Use the library in this folder instead of the current one, for this run only "
                      "(omabook libraries --use changes the one in use).",
                      "folder"});
    parser.addPositionalArgument("what", "start, list or show.", "start <photo>... | list | show <scan>");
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
    print(stderr, parser.helpText().trimmed());
    return 1;
}
