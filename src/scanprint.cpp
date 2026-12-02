#include "scanprint.h"

#include <QJsonArray>
#include <algorithm>
#include <cstdio>
#include <optional>

#include "clioutput.h"
#include "library.h"

using namespace Qt::StringLiterals;
using CliOutput::print;
using Scans::Finding;

namespace {

// The book a finding's paper copy is of, while the copy is there.
[[nodiscard]] std::optional<Book> bookFor(const Library &library, const Finding &finding) {
    const qint64 book = Scans::bookOf(library, finding);
    return book > 0 ? library.book(book) : std::nullopt;
}

// What became of a finding, in a few words.
[[nodiscard]] QString became(const Library &library, const Finding &finding) {
    switch (finding.state) {
    case Finding::State::Added:
        if (const auto book = bookFor(library, finding))
            return u"paper copy %1 of book %2\t%3"_s.arg(finding.copy).arg(book->id).arg(book->meta.title);
        return u"paper copy %1, since removed"_s.arg(finding.copy);
    case Finding::State::Waiting:
        if (finding.why == Finding::Why::Several)
            return u"the catalogs know several books by that title: say the author too, or its ISBN"_s;
        return finding.why == Finding::Why::NotLookedUp ? u"no catalog could be asked"_s : u"no catalog that is on knows it"_s;
    case Finding::State::Dismissed:
        break;
    }
    return {};
}

} // namespace

QJsonObject ScanPrint::findingJson(const Library &library, const Finding &finding) {
    QJsonObject object = finding.toJson();
    if (const auto book = bookFor(library, finding)) {
        object.insert("book", book->id);
        object.insert("title", book->meta.title);
    }
    return object;
}

QJsonObject ScanPrint::scanJson(const Library &library, const Scans::Scan &scan) {
    QJsonObject object = scan.toJson();
    QJsonArray findings;
    for (const Finding &finding : scan.findings)
        findings << findingJson(library, finding);
    object.insert("findings", findings);
    QJsonArray books;
    for (const Scans::Came &came : Scans::books(library, scan)) {
        QJsonArray copies;
        for (const qint64 copy : came.copies)
            copies << copy;
        const auto book = library.book(came.book);
        books << QJsonObject{{"book", came.book}, {"title", book ? book->meta.title : QString()}, {"copies", copies}};
    }
    object.insert("books", books);
    return object;
}

qsizetype ScanPrint::count(const Scans::Scan &scan, Finding::State state) {
    return std::ranges::count(scan.findings, state, &Finding::state);
}

QString ScanPrint::summary(const Scans::Scan &scan) {
    return u"Scan %1: %2, %3 added, %4 waiting, %5 dismissed"_s.arg(scan.id)
        .arg(scan.photos.size() == 1 ? u"1 photo"_s : u"%1 photos"_s.arg(scan.photos.size()))
        .arg(count(scan, Finding::State::Added))
        .arg(count(scan, Finding::State::Waiting))
        .arg(count(scan, Finding::State::Dismissed));
}

QString ScanPrint::line(const Library &library, const Finding &finding) {
    return u"%1\t%2\t%3\t%4"_s.arg(finding.id)
        .arg(finding.toJson().value("state").toString(), Scans::readJson(finding.read).value("isbn").toString(), became(library, finding));
}

void ScanPrint::say(const Library &library, const Scans::Scan &scan, bool json) {
    if (json) {
        CliOutput::printJson(scanJson(library, scan));
        return;
    }
    print(stdout, summary(scan));
    for (const Finding &finding : scan.findings)
        print(stdout, line(library, finding));
}
