#include "aiversions.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <algorithm>

#include "changelog.h"
#include "changelogfields.h"
#include "chronology.h"
#include "graph.h"
#include "library.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

using AiVersions::Feature;

struct Row {
    Feature feature{};
    QLatin1StringView name;
    int version = 0;
};

constexpr std::array table{Row{Feature::Graph, "graph"_L1, 1}, Row{Feature::Chronology, "chronology"_L1, 2},
                           Row{Feature::Connections, "connections"_L1, 1}, Row{Feature::Style, "style"_L1, 1}};

// What a version brought.
struct Gain {
    Feature feature;
    int version;
    QString said;
};

// In the desktop's language where a translator is installed.
class Words {
    Q_DECLARE_TR_FUNCTIONS(AiVersions)

public:
    [[nodiscard]] static QList<Gain> brought() {
        return {
            {Feature::Graph, 1, tr("The people, places and ideas of the book, and how they relate.")},
            {Feature::Chronology, 1, tr("When the book's events happen, on timelines.")},
            {Feature::Chronology, 2,
             tr("Events that really happened are dated from Wikidata, looked up by their name alone, which can be switched off.")},
            {Feature::Connections, 1, tr("Connections to the other books you have read.")},
            {Feature::Style, 1, tr("How each chapter is written.")},
        };
    }
};

[[nodiscard]] const Row &rowOf(Feature feature) { return table.at(static_cast<std::size_t>(feature)); }

[[nodiscard]] QJsonObject olderJson(const AiVersions::Older &older) {
    QJsonObject object{{"v"_L1, older.version}, {"until"_L1, older.until.toJson()}};
    if (older.done)
        object.insert("done"_L1, older.done->toJson());
    return object;
}

// Whether the graph tells of any time or timeline learned in a book.
[[nodiscard]] bool tellsOfTime(const Library &library, qint64 book) {
    const Graph graph(library);
    const GraphView view = graph.ofBook(book);
    if (std::ranges::any_of(view.edges,
                            [book](const GraphEdge &edge) { return edge.kind == Chronology::onRelation() && edge.learned.bookId == book; }))
        return true;
    QList<qint64> things;
    for (const GraphNode &node : view.nodes)
        things << node.id;
    const auto facts = graph.factsOf(things);
    return std::ranges::any_of(facts, [book](const QList<GraphFact> &of) {
        return std::ranges::any_of(
            of, [book](const GraphFact &fact) { return fact.kind == Chronology::whenFact() && fact.revealed.place.bookId == book; });
    });
}

} // namespace

bool AiVersions::anything(const Library &library) {
    return ChangeLog::query(library, u"SELECT 1 FROM notes WHERE kind = 'graph' AND text <> '' LIMIT 1"_s).next()
           || Graph(library).anyChapterDescribed();
}

int AiVersions::current(Feature feature) { return rowOf(feature).version; }

QString AiVersions::name(Feature feature) { return rowOf(feature).name.toString(); }

QStringList AiVersions::gains(Feature feature, int since) {
    QStringList said;
    for (const Gain &gain : Words::brought())
        if (gain.feature == feature && gain.version > since)
            said << gain.said;
    return said;
}

QString AiVersions::signature() {
    QStringList versions;
    for (const Row &row : table)
        versions << QString(row.name) + u'=' + QString::number(row.version);
    return versions.join(u',');
}

QString AiVersions::Record::written() const {
    QJsonObject object{{"v"_L1, version}};
    if (to)
        object.insert("to"_L1, to->toJson());
    if (older)
        object.insert("older"_L1, olderJson(*older));
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

std::optional<AiVersions::Record> AiVersions::Record::read(const QString &value) {
    const QJsonObject object = QJsonDocument::fromJson(value.toUtf8()).object();
    if (!object.value("v"_L1).isDouble())
        return std::nullopt;
    Record record{.version = object.value("v"_L1).toInt(), .to = {}, .older = {}};
    if (object.value("to"_L1).isObject())
        record.to = BookPlace::fromJson(object.value("to"_L1).toObject());
    if (const QJsonObject older = object.value("older"_L1).toObject(); !older.isEmpty()) {
        record.older =
            Older{.version = older.value("v"_L1).toInt(), .done = {}, .until = BookPlace::fromJson(older.value("until"_L1).toObject())};
        if (older.value("done"_L1).isObject())
            record.older->done = BookPlace::fromJson(older.value("done"_L1).toObject());
    }
    return record;
}

QString AiVersions::field(Feature feature) { return feature == Feature::Style ? QString() : u"ai:"_s + name(feature); }

std::optional<AiVersions::Record> AiVersions::of(const Library &library, qint64 book, Feature feature) {
    const QString key = field(feature);
    const QString gid = key.isEmpty() ? QString() : Spaces::bookId(library, book);
    if (gid.isEmpty())
        return std::nullopt;
    const ChangeLogFields::Map logged = ChangeLogFields::logged(library, u"book"_s, gid);
    const auto said = logged.constFind(key);
    return said == logged.cend() ? std::nullopt : Record::read(said->value);
}

void AiVersions::write(const Library &library, qint64 book, Feature feature, const Record &record) {
    const QString key = field(feature);
    const QString gid = key.isEmpty() ? QString() : Spaces::bookId(library, book);
    if (gid.isEmpty())
        return;
    if (const auto before = of(library, book, feature); before && before->written() == record.written())
        return;
    const Library::Batch batch(library);
    ChangeLog::append(library, {.space = Spaces::personalSpace(library),
                                .entity = u"book"_s,
                                .id = gid,
                                .field = key,
                                .value = record.written(),
                                .hlc = std::nullopt});
}

int AiVersions::unrecorded(const Library &library, qint64 book, Feature feature) {
    switch (feature) {
    case Feature::Chronology:
        return tellsOfTime(library, book) ? 1 : 0;
    case Feature::Connections:
        return library.notes(book, u"graphlinks"_s).text.isEmpty() ? 0 : 1;
    case Feature::Graph:
    case Feature::Style:
        break;
    }
    return 1;
}

void AiVersions::beginning(const Library &library, qint64 book, bool builtBefore) {
    // The connections of a graph begun now are of this version too, though none
    // are made yet: they are compared as the graph grows, not brought up to date.
    for (const Feature feature : {Feature::Graph, Feature::Chronology, Feature::Connections})
        if (!of(library, book, feature))
            write(library, book, feature,
                  {.version = builtBefore ? unrecorded(library, book, feature) : current(feature), .to = {}, .older = {}});
}

void AiVersions::reached(const Library &library, qint64 book, const BookPlace &place) {
    for (const Feature feature : {Feature::Graph, Feature::Chronology})
        if (auto record = of(library, book, feature)) {
            record->to = place;
            write(library, book, feature, *record);
        }
}

void AiVersions::afresh(const Library &library, qint64 book) {
    for (const Feature feature : {Feature::Graph, Feature::Chronology})
        write(library, book, feature, {.version = current(feature), .to = {}, .older = {}});
}
