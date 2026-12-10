#pragma once

// A stand-in wiki and the reference-work plugin that reads it (#442, #451),
// for the tests of reference works on the command line and in the window. The
// wiki is a server on this computer and the plugin only reads its answers:
// nothing leaves the machine.

#include <QDir>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrlQuery>
#include <QtTest>

#include "bookops.h"
#include "fixtures.h"
#include "graph.h"
#include "httpserver.h"
#include "library.h"
#include "referencelookup.h"
#include "referenceworks.h"

namespace StandIn {

using namespace Qt::StringLiterals;

// The plugin: it knows the wiki's answers, and nothing else.
inline QByteArray manifest(const QStringList &permissions = {}) {
    const QJsonObject reference{
        {"title", "Stand-in wiki"},    {"host", "wiki.example.org"}, {"search", "/api/search?q={name}"},
        {"page", "/api/page?id={id}"}, {"link", "/wiki/{id}"},       {"covers", QJsonObject{{"authors", QJsonArray{"Brandon Sanderson"}}}}};
    return QJsonDocument(QJsonObject{{"name", "Stand-in wiki"},
                                     {"version", "1.0"},
                                     {"script", "main.js"},
                                     {"permissions", QJsonArray::fromStringList(permissions)},
                                     {"reference", reference}})
        .toJson();
}

inline const QByteArray script = R"js(
function searched(name, answer) {
    // A plugin that tries to have more asked than the wiki answered.
    if (name === "Kaladin")
        return ["Somewhere else"];
    return JSON.parse(answer).ids;
}
function read(id, answer) { return JSON.parse(answer); }
)js";

// The plugin's files in a folder of plugins, as "standwiki".
inline bool install(const QString &plugins, const QStringList &permissions = {}) {
    return QDir().mkpath(plugins + u"/standwiki"_s) && Fixtures::write(plugins + u"/standwiki/plugin.json"_s, manifest(permissions))
           && Fixtures::write(plugins + u"/standwiki/main.js"_s, script);
}

[[nodiscard]] inline QJsonObject cite(const QString &chapter, const QString &work = u"The Way of Kings"_s) {
    return {{"work", work}, {"chapter", chapter}};
}

[[nodiscard]] inline QJsonObject same(const QString &name, const QJsonObject &cited) {
    return {{"kind", "same"}, {"name", name}, {"cite", cited}};
}

// The wiki, as far as it is asked: a search by name, and a page by its id.
class Wiki {
public:
    Wiki() : m_server([this](const HttpRequest &request) { return answer(request); }) {
        const auto port = m_server.listen(QHostAddress::LocalHost, 0);
        qputenv("OMABOOK_REFERENCE_STANDIN", "http://127.0.0.1:" + QByteArray::number(port.value_or(0)));
    }
    Wiki(const Wiki &) = delete;
    Wiki &operator=(const Wiki &) = delete;
    Wiki(Wiki &&) = delete;
    Wiki &operator=(Wiki &&) = delete;
    ~Wiki() { qunsetenv("OMABOOK_REFERENCE_STANDIN"); }

    QHash<QString, QStringList> found; // the ids of the pages a name finds
    QHash<QString, QJsonObject> pages; // by id
    QStringList paths;                 // of every request
    QList<QUrlQuery> asked;

    // Every value sent, one to a line.
    [[nodiscard]] QStringList sent() const {
        QStringList values;
        for (const QUrlQuery &query : asked)
            for (const auto &[key, value] : query.queryItems(QUrl::FullyDecoded))
                values << value;
        return values;
    }

private:
    [[nodiscard]] HttpResponse answer(const HttpRequest &request) {
        paths << request.path;
        asked << request.query;
        if (request.path == "/api/search"_L1) {
            const QStringList ids = found.value(request.query.queryItemValue(u"q"_s, QUrl::FullyDecoded));
            return HttpResponse::json(200, QJsonDocument(QJsonObject{{"ids", QJsonArray::fromStringList(ids)}}).toJson());
        }
        const QString id = request.query.queryItemValue(u"id"_s, QUrl::FullyDecoded);
        return HttpResponse::json(pages.contains(id) ? 200 : 404, QJsonDocument(pages.value(id)).toJson());
    }

    HttpServer m_server;
};

inline const QStringList kingsChapters{u"Prologue: To Kill"_s, u"Chapter 1: Stormblessed"_s, u"Chapter 2: Honor Is Dead"_s,
                                       u"Interlude I-1: Ishikk"_s, u"Chapter 3: City of Bells"_s};

// Books of a library with their chapters, the things met in them, and a reader in them.
struct Books {
    Library &library;
    QString folder; // where their files are written

    qint64 book(const QString &title, const QString &author, const QStringList &chapters) const {
        QList<Fixtures::Chapter> written;
        for (const QString &chapter : chapters)
            written.append({chapter, u"<p>SECRETPROSE Wit said nothing of it in "_s + chapter + u".</p>"_s});
        const QString file = folder + u'/' + title + u".epub"_s;
        if (!Fixtures::chapteredEpub(file, title, written))
            return 0;
        const qint64 id = library.add(file).id;
        BookMeta meta = library.book(id)->meta;
        meta.authors = {author};
        library.setMeta(id, meta);
        return id;
    }
    // The section a chapter of a book is, by its title in the contents.
    [[nodiscard]] int section(qint64 book, const QString &title) const {
        QString error;
        const auto document = BookOps::open(&library, QString::number(book), &error);
        for (const TocEntry &entry : document ? document->toc() : QList<TocEntry>())
            if (entry.title == title)
                return entry.section;
        return -1;
    }
    [[nodiscard]] GraphPlace in(qint64 book, const QString &chapter, double fraction) const {
        return {book, section(book, chapter), fraction};
    }
    qint64 meet(const QString &kind, const QString &name, const GraphPlace &at) const {
        return Graph(library).upsert({}, kind, name, {}, {}, at);
    }
    ReferenceLookup::Done look(qint64 book) const {
        return ReferenceLookup::run(library, book, {book, 99, 1.0}, {}, ReferenceWorks::all());
    }
    void readTo(const GraphPlace &at) const {
        library.setProgress(at.bookId, {.place = at.inBook(), .percent = 50, .updated = 1'700'000'000});
    }
};

} // namespace StandIn
