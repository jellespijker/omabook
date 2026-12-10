#include "aiupdate.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <algorithm>
#include <memory>

#include "aiupdatework.h"
#include "bookops.h"
#include "formats.h"
#include "graphlinks.h"
#include "graphtimespass.h"
#include "referencelookup.h"
#include "referenceworks.h"
#include "settings.h"
#include "styledescribe.h"

namespace {

using AiVersions::Feature;
using namespace AiUpdateWork;

[[nodiscard]] QJsonArray namesOf(const QList<Feature> &features) {
    QJsonArray names;
    for (const Feature feature : features)
        names << AiVersions::name(feature);
    return names;
}

// The requests describing a book's chapters takes. Where none is missing after
// all (each was described by hand), that is noted, so the book isn't listed again.
[[nodiscard]] QList<QList<GraphBuild::Passage>> describing(const Library &library, qint64 book, const StyleDescribe::Again &again) {
    const auto asked = StyleDescribe::asked(library, book, again);
    if (const auto built = builtOf(library, book); asked && asked->isEmpty() && again.missing && built)
        AiVersions::caughtUp(library, book, *built, again.missing->upTo);
    return asked.value_or(QList<QList<GraphBuild::Passage>>());
}

// The requests a book's due work takes, counted from its text as run() would cut it.
void count(const Library &library, const Due &due, const Document &document, AiUpdate::Plan::Item &item) {
    const qint64 book = item.book;
    const auto add = [&item](qsizetype characters) {
        ++item.requests;
        item.characters += characters;
    };
    if (due.graph)
        for (const auto &chunk : GraphBuild::chunks(GraphBuild::passages(document, due.graph->after(book), due.graph->cap(book))))
            add(GraphBuild::size(chunk));
    else if (due.chronology)
        for (const auto &part : GraphTimesPass::parts(library, book, document, due.chronology->after(book), due.chronology->cap(book)))
            if (!part.events.isEmpty())
                add(GraphBuild::size(part.passages));
    // One more at most, to tell real events of the same name apart (#321).
    if ((due.graph || due.chronology) && Settings().historyLookup())
        ++item.requests;
    // And those to the reference works of plugins: a search for each thing, and its pages (#442).
    if (due.lookUp)
        item.lookups = ReferenceLookup::requests(library, book, *due.lookUp, ReferenceWorks::all());
    if (due.style)
        for (const auto &chapters : describing(library, book, *due.style))
            add(GraphBuild::size(chapters));
    if (due.connections) {
        const auto offer = GraphLinks::offer(library, book, *due.connections);
        add(GraphLinks::request(library, book, offer).messages.value(0).text.size());
    }
}

[[nodiscard]] AiUpdate::Plan::Item itemOf(const Library &library, qint64 id) {
    AiUpdate::Plan::Item item;
    item.book = id;
    const auto book = library.book(id);
    if (!book) {
        item.skipped = Failure(Failure::Code::NoSuchBook, {QString::number(id)}).text();
        return item;
    }
    item.title = book->meta.title;
    const Due due = dueOf(library, *book);
    if (!due.any()) {
        item.skipped =
            due.ahead ? QString("The rest lies past the place you read to, and nothing past it is sent.") : QString("It is up to date.");
        return item;
    }
    QString error;
    const QString file = BookOps::readableFile(library, id, &error);
    const auto document = file.isEmpty() ? nullptr : Formats::open(file, &error);
    if (!document) {
        item.skipped = book->formats.isEmpty() ? Failure(Failure::Code::AiUpdateNoFile).text() : error;
        return item;
    }
    item.features = due.features();
    item.gains = due.gains();
    item.upTo = due.reader;
    count(library, due, *document, item);
    if (item.requests == 0 && item.features == QList<Feature>{Feature::Style})
        item.skipped = QString("It is up to date.");
    return item;
}

} // namespace

QJsonObject AiUpdate::Behind::toJson() const {
    return {{"book", book}, {"title", title}, {"features", namesOf(features)}, {"gains", QJsonArray::fromStringList(gains)}};
}

QList<AiUpdate::Behind> AiUpdate::behind(const Library &library, const std::optional<QList<qint64>> &books) {
    QList<Behind> behind;
    for (const Book &book : library.books()) {
        if (books && !books->contains(book.id))
            continue;
        const Due due = dueOf(library, book);
        if (due.any())
            behind.append({book.id, book.meta.title, due.features(), due.gains()});
    }
    return behind;
}

QString AiUpdate::Plan::mark() const {
    QStringList said;
    for (const Item &item : items)
        if (item.skipped.isEmpty())
            said << QString("%1:%2:%3:%4:%5:%6:%7")
                        .arg(item.book)
                        .arg(QString::fromUtf8(QJsonDocument(namesOf(item.features)).toJson(QJsonDocument::Compact)))
                        .arg(item.requests)
                        .arg(item.characters)
                        .arg(item.upTo ? item.upTo->section : -1)
                        .arg(item.upTo ? item.upTo->fraction : 0.0)
                        .arg(item.lookups);
    return QString::fromLatin1(QCryptographicHash::hash(said.join(';').toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
}

QJsonObject AiUpdate::Plan::toJson() const {
    QJsonArray array;
    for (const Item &item : items) {
        QJsonObject object{{"book", item.book},
                           {"title", item.title},
                           {"features", namesOf(item.features)},
                           {"gains", QJsonArray::fromStringList(item.gains)},
                           {"requests", item.requests},
                           {"lookups", item.lookups},
                           {"characters", item.characters}};
        if (!item.skipped.isEmpty())
            object.insert("skipped", item.skipped);
        array << object;
    }
    return {{"books", books},     {"requests", requests}, {"lookups", lookups}, {"characters", characters},
            {"tokens", tokens()}, {"plan", mark()},       {"items", array}};
}

AiUpdate::Plan AiUpdate::plan(const Library &library, const QList<qint64> &books) {
    Plan plan;
    QSet<qint64> taken;
    for (const qint64 id : books) {
        if (taken.contains(id))
            continue;
        taken << id;
        const Plan::Item item = itemOf(library, id);
        if (item.skipped.isEmpty()) {
            ++plan.books;
            plan.requests += item.requests;
            plan.lookups += item.lookups;
            plan.characters += item.characters;
        }
        plan.items << item;
    }
    return plan;
}

QJsonObject AiUpdate::Done::toJson() const {
    return {{"books", books},
            {"requests", requests},
            {"times", times},
            {"looked_up", lookedUp},
            {"connections", connections},
            {"chapters", chapters},
            {"stopped", stopped},
            {"problems", QJsonArray::fromStringList(problems)}};
}

AiUpdate::Done AiUpdate::run(Library &library, const Plan &plan, const GraphBuild::Asker &ask, const std::function<bool()> &stop,
                             const std::function<void(int, int, const QString &, const Done &)> &said) {
    Done done;
    int index = -1;
    for (const Plan::Item &item : plan.items) {
        if (!item.skipped.isEmpty() || !item.upTo)
            continue;
        ++index;
        done.stopped = done.stopped || (stop && stop());
        if (done.stopped)
            break;
        // As the book is now, never further than the plan had it: what was
        // synced in or done meanwhile is not sent again.
        const auto book = library.book(item.book);
        if (!book)
            continue;
        Run work{.library = library, .item = item, .done = done, .ask = ask, .stop = stop, .said = [&] {
                     if (said)
                         said(index, plan.books, item.title, done);
                 }};
        Due due = dueOf(library, *book, item.upTo);
        due.keepOnly(item.features);
        bringUp(work, due);
        ++done.books;
        work.said();
    }
    return done;
}
