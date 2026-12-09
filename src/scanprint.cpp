#include "scanprint.h"

#include <QJsonArray>
#include <algorithm>
#include <cstdio>
#include <optional>
#include <variant>

#include "clioutput.h"
#include "copyops.h"
#include "library.h"
#include "scanshelves.h"
#include "spots.h"

using namespace Qt::StringLiterals;
using CliOutput::print;
using Scans::Finding;

namespace {

// The book a finding's paper copy is of, while the copy is there.
[[nodiscard]] std::optional<Book> bookFor(const Library &library, const Finding &finding) {
    const qint64 book = Scans::bookOf(library, finding);
    return book > 0 ? library.book(book) : std::nullopt;
}

// Where a copy stands, as its path.
[[nodiscard]] QString whereIs(const Library &library, const PaperCopy &copy) {
    const SpotTree spots(library);
    return spots.pathText(spots.standing(copy.details.spot));
}

// The copy that stands elsewhere of a finding that waits as moved, while it is there.
[[nodiscard]] std::optional<PaperCopy> elsewhereFor(const Library &library, const Finding &finding) {
    const bool moved = finding.state == Finding::State::Waiting && finding.why == Finding::Why::Moved;
    return moved ? PaperCopies::copy(library, finding.copy) : std::nullopt;
}

// Why a finding waits, in a few words.
[[nodiscard]] QString waits(const Library &library, const Finding &finding) {
    switch (finding.why) {
    case Finding::Why::Several:
        return u"the catalogs know several books by that title: say the author too, or its ISBN"_s;
    case Finding::Why::NotLookedUp:
        return u"no catalog could be asked"_s;
    case Finding::Why::Moved:
        if (const auto copy = elsewhereFor(library, finding)) {
            const auto book = library.book(copy->book);
            return u"moved, or a second copy? Paper copy %1 stands in %2: omabook scan moved %3, or omabook scan second %3\t%4"_s
                .arg(copy->id)
                .arg(whereIs(library, *copy), QString::number(finding.id), book ? book->meta.title : QString());
        }
        return u"moved, or a second copy? Its copy %1 was removed since: correct it, or dismiss it"_s.arg(finding.copy);
    case Finding::Why::Unread:
        return u"no title could be read: correct it by its title, or dismiss it"_s;
    case Finding::Why::Partly:
        return u"only part of the title could be read: correct it by its title, or dismiss it"_s;
    case Finding::Why::None:
    case Finding::Why::Unknown:
        break;
    }
    return u"no catalog that is on knows it"_s;
}

// How a spine's book was added, in a few words; nothing for a barcode's (#385).
[[nodiscard]] QString addedAs(const Finding &finding) {
    const auto *const spine = std::get_if<Scans::SpineRead>(&finding.read);
    if (spine == nullptr)
        return {};
    return spine->catalog ? u", added with a catalog's details"_s : u", added as read"_s;
}

// What was read, in a few words: an ISBN, or a spine's title and author as printed.
[[nodiscard]] QString readText(const Finding &finding) {
    const auto *const spine = std::get_if<Scans::SpineRead>(&finding.read);
    if (spine == nullptr)
        return Scans::isbnOf(finding.read);
    if (spine->title.isEmpty())
        return u"(no title read)"_s;
    QString said = u"“%1%2”"_s.arg(spine->title, spine->partly ? u"…"_s : QString());
    if (!spine->author.isEmpty())
        said += u" by "_s + spine->author;
    return said;
}

// What became of a finding, in a few words.
[[nodiscard]] QString became(const Library &library, const Finding &finding) {
    const auto book = bookFor(library, finding);
    switch (finding.state) {
    case Finding::State::Added:
        if (book)
            return u"paper copy %1 of book %2%3\t%4"_s.arg(finding.copy).arg(book->id).arg(addedAs(finding), book->meta.title);
        return u"paper copy %1, since removed"_s.arg(finding.copy);
    case Finding::State::Seen:
        if (book)
            return u"paper copy %1 of book %2, there already\t%3"_s.arg(finding.copy).arg(book->id).arg(book->meta.title);
        return u"paper copy %1, there already, since removed"_s.arg(finding.copy);
    case Finding::State::Same:
        return u"the same as finding %1, seen in another photo too"_s.arg(finding.same);
    case Finding::State::Waiting:
        return waits(library, finding);
    case Finding::State::Dismissed:
        break;
    }
    return {};
}

// What a scan's summary says beyond the three counts every scan has: how many
// findings were there already, and how many were seen in another photo too.
[[nodiscard]] QString beyond(const Scans::Scan &scan) {
    QString said;
    if (const qsizetype there = ScanPrint::count(scan, Finding::State::Seen); there > 0)
        said += u", %1 there already"_s.arg(there);
    if (const qsizetype same = ScanPrint::count(scan, Finding::State::Same); same > 0)
        said += u", %1 seen in another photo too"_s.arg(same);
    return said;
}

} // namespace

QJsonObject ScanPrint::findingJson(const Library &library, const Finding &finding) {
    QJsonObject object = finding.toJson();
    if (const auto book = bookFor(library, finding)) {
        object.insert("book", book->id);
        object.insert("title", book->meta.title);
    }
    if (const auto copy = elsewhereFor(library, finding)) {
        const auto book = library.book(copy->book);
        object.insert("book", copy->book);
        object.insert("title", book ? book->meta.title : QString());
        object.insert("spot_path", whereIs(library, *copy));
    }
    return object;
}

QJsonObject ScanPrint::scanJson(const Library &library, const Scans::Scan &scan) {
    QJsonObject object = scan.toJson();
    const SpotTree spots(library);
    QJsonArray photos;
    for (const Scans::Photo &photo : scan.photos) {
        QJsonObject described = photo.toJson();
        described.insert("spot_path", spots.pathText(spots.standing(photo.spot)));
        photos << described;
    }
    object.insert("photos", photos);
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
    QJsonArray shelves;
    for (const ScanShelves::Shelf &shelf : ScanShelves::of(scan))
        shelves << shelf.toJson();
    object.insert("shelves", shelves);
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
               .arg(count(scan, Finding::State::Dismissed))
           + beyond(scan);
}

QString ScanPrint::line(const Library &library, const Finding &finding) {
    return u"%1\t%2\t%3\t%4"_s.arg(finding.id).arg(finding.toJson().value("state").toString(), readText(finding), became(library, finding));
}

void ScanPrint::say(const Library &library, const Scans::Scan &scan, bool json, const QList<PaperCopy> *notSeen) {
    const bool intoASpot = std::ranges::any_of(scan.photos, [](const Scans::Photo &photo) { return !photo.spot.isEmpty(); });
    const SpotTree spots(library);
    if (json) {
        QJsonObject said = scanJson(library, scan);
        if (intoASpot && notSeen != nullptr) {
            QJsonArray unseen;
            for (const PaperCopy &copy : *notSeen) {
                QJsonObject described = CopyOps::described(library, copy, spots);
                const auto book = library.book(copy.book);
                described.insert("title", book ? book->meta.title : QString());
                unseen << described;
            }
            said.insert("not_seen", unseen);
        }
        CliOutput::printJson(said);
        return;
    }
    print(stdout, summary(scan));
    for (const Finding &finding : scan.findings)
        print(stdout, line(library, finding));
    // The shelves seen, offered as spots and not made (#385).
    for (const ScanShelves::Shelf &shelf : ScanShelves::of(scan))
        print(stdout, u"Shelf %1 of photo %2, %3 spines: make it a spot with omabook scan shelf %4 --name \"Shelf %1\""_s.arg(shelf.number)
                          .arg(shelf.photo)
                          .arg(shelf.findings.size())
                          .arg(shelf.findings.first()));
    if (notSeen == nullptr)
        return;
    for (const PaperCopy &copy : *notSeen) {
        const auto book = library.book(copy.book);
        print(stdout, u"Not seen, and left where it stands: paper copy %1 of book %2 in %3\t%4"_s.arg(copy.id).arg(copy.book).arg(
                          spots.pathText(spots.standing(copy.details.spot)), book ? book->meta.title : QString()));
    }
}
