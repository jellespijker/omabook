#include "scriptreading.h"

#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <memory>
#include <optional>

#include "bookplace.h"
#include "bookspaces.h"
#include "booktext.h"
#include "document.h"
#include "formats.h"
#include "library.h"
#include "pluginmarkmatch.h"
#include "pluginmarks.h"
#include "scriptplugin.h"
#include "spaces.h"
#include "styleprofile.h"
#include "tenancy.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QString compact(const QJsonValue &value) {
    return QString::fromUtf8(QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact)).mid(1).chopped(1);
}

[[nodiscard]] QJsonObject parsed(const QString &json) { return QJsonDocument::fromJson(json.toUtf8()).object(); }

// The book's text, as a passage's places count it: of the first of its files Omabook reads itself.
[[nodiscard]] std::unique_ptr<Document> opened(const Library &library, const Book &book) {
    for (const QString &format : book.formats)
        if (Formats::readable(format))
            return Formats::open(library.formatPath(book.id, format));
    return nullptr;
}

// What a plugin hands make(): a passage, a selection ({book, passage}), or a place, with words chosen there or none.
[[nodiscard]] Passage passageOf(const BookText &text, const QJsonObject &given) {
    const QJsonObject passage = given.contains("passage"_L1) ? given.value("passage"_L1).toObject() : given;
    if (passage.contains("from"_L1)) {
        Passage said = Passage::fromJson(passage);
        // Its words placed in the book's text, where they are now.
        if (const std::optional<FoundPassage> found = said.findAgain(text))
            return found->passage;
        return said;
    }
    const BookPlace place = BookPlace::fromJson(passage);
    const QString words = passage.value("quote"_L1).toString().simplified();
    if (words.isEmpty())
        return Passage::at(text, place);
    const Passage chosen{.from = place, .to = place, .quote = words, .before = {}, .after = {}};
    const std::optional<FoundPassage> found = chosen.findAgain(text);
    return found ? found->passage : Passage{};
}

// The marks a script gave, each {text, tooltip, before, after}; else the
// number of the first that isn't that.
[[nodiscard]] std::expected<QList<PluginMarks::Mark>, qsizetype> marksOf(const QString &json) {
    QList<PluginMarks::Mark> marks;
    const QJsonArray given = QJsonDocument::fromJson(json.toUtf8()).array();
    for (qsizetype i = 0; i < given.size(); ++i) {
        const QJsonObject mark = given.at(i).toObject();
        const auto words = [&mark](QLatin1StringView key, bool needed) {
            const QJsonValue value = mark.value(key);
            return value.isString() || (!needed && (value.isUndefined() || value.isNull()));
        };
        if (!words("text"_L1, true) || !words("tooltip"_L1, true) || !words("before"_L1, false) || !words("after"_L1, false))
            return std::unexpected(i);
        marks.append({mark.value("text"_L1).toString(), mark.value("tooltip"_L1).toString(), mark.value("before"_L1).toString(),
                      mark.value("after"_L1).toString()});
    }
    return marks;
}

} // namespace

QJsonObject ScriptBook::of(const Library *library, const Book &book, bool whole) {
    QJsonObject object = book.toJson();
    // Book::toJson gives `generated` and `identifiers` always, as the command line does (#128).
    object.insert("has_cover", book.hasCover);
    if (!library)
        return object;
    object.insert("global_id", Spaces::bookId(*library, book.id));
    if (whole) {
        QJsonObject files;
        for (const QString &format : book.formats)
            files.insert(format, library->formatPath(book.id, format));
        object.insert("files", files);
        object.insert("cover", library->coverPath(book.id));
    }
    return object;
}

QJSValue ScriptReading::build(QJSEngine &engine) {
    QFile wrapper(u":/scriptreading.js"_s);
    if (!wrapper.open(QIODevice::ReadOnly))
        return engine.newErrorObject(QJSValue::GenericError, u"Omabook's own side of omabook.passages is missing."_s);
    QJSEngine::setObjectOwnership(this, QJSEngine::CppOwnership);
    return engine.evaluate(QString::fromUtf8(wrapper.readAll()), u"omabook-api/reading"_s).call({engine.newQObject(this)});
}

Library *ScriptReading::library() const { return m_plugin->m_services.library ? m_plugin->m_services.library() : nullptr; }

void ScriptReading::fail(const QString &why) { m_plugin->m_engine.throwError(why); }

QString ScriptReading::selection() const {
    const QJsonObject selected = m_plugin->m_services.selection ? m_plugin->m_services.selection() : QJsonObject();
    return selected.isEmpty() ? u"null"_s : compact(selected);
}

QString ScriptReading::make(double book, const QString &given) {
    const Library *library = this->library();
    const std::optional<Book> found = library ? library->book(static_cast<qint64>(book)) : std::nullopt;
    if (!found) {
        fail(u"There is no book %1 in the library."_s.arg(static_cast<qint64>(book)));
        return {};
    }
    const std::unique_ptr<Document> document = opened(*library, *found);
    if (!document) {
        fail(u"Book %1 has no file Omabook reads itself, so it has no passages."_s.arg(found->id));
        return {};
    }
    const QJsonObject asked = parsed(given);
    const BookText text(*document);
    const Passage passage = passageOf(text, asked);
    if (passage.quote.isEmpty() && !asked.value("quote"_L1).toString().simplified().isEmpty()) {
        fail(u"Those words aren't in the book near that place."_s);
        return {};
    }
    return compact(passage.toJson());
}

QString ScriptReading::find(double book, const QString &passage) {
    const Library *library = this->library();
    const std::optional<Book> found = library ? library->book(static_cast<qint64>(book)) : std::nullopt;
    const std::unique_ptr<Document> document = found ? opened(*library, *found) : nullptr;
    if (!document)
        return u"null"_s;
    const std::optional<FoundPassage> again = Passage::fromJson(parsed(passage)).findAgain(BookText(*document));
    return again ? compact(QJsonObject{{"passage", again->passage.toJson()}, {"confidence", again->confidence}}) : u"null"_s;
}

QString ScriptReading::byGlobalId(const QString &id) {
    const Library *library = this->library();
    const qint64 here = library && !id.isEmpty() ? Spaces::localId(*library, u"book"_s, id) : 0;
    const std::optional<Book> book = here > 0 ? library->book(here) : std::nullopt;
    return book ? compact(ScriptBook::of(library, *book)) : u"null"_s;
}

QString ScriptReading::sharedIn(double book) {
    QJsonArray spaces;
    if (const Library *library = this->library())
        for (const BookSpaces::Held &held : BookSpaces::of(*library, static_cast<qint64>(book)))
            spaces << QJsonObject{{"space", held.space}, {"kind", held.kind}, {"name", held.name}, {"collection", held.collection}};
    return compact(spaces);
}

std::unique_ptr<Document> ScriptReading::markable(double book, int section) {
    const Library *library = this->library();
    const std::optional<Book> found = library ? library->book(static_cast<qint64>(book)) : std::nullopt;
    if (!found) {
        fail(u"There is no book %1 in the library."_s.arg(static_cast<qint64>(book)));
        return nullptr;
    }
    std::unique_ptr<Document> document = opened(*library, *found);
    if (!document) {
        fail(u"Book %1 has no format Omabook reads itself."_s.arg(found->id));
        return nullptr;
    }
    if (section < 0 || section >= document->count()) {
        fail(u"This book has sections 0 to %1."_s.arg(document->count() - 1));
        return nullptr;
    }
    return document;
}

int ScriptReading::setMarks(double book, int section, const QString &marks) {
    const std::expected<QList<PluginMarks::Mark>, qsizetype> given = marksOf(marks);
    if (!given) {
        fail(u"Mark %1 should be {text, tooltip, before, after}: text and tooltip strings, before and after strings or "
             "left out."_s.arg(given.error()));
        return 0;
    }
    const std::unique_ptr<Document> document = markable(book, section);
    // A PDF's and a comic's pages are not marked.
    if (!document || document->kind() == Document::Pages)
        return 0;
    const QList<PluginMarks::Mark> kept = PluginMarks::kept(*given);
    const PluginMarks::Place place{QFileInfo(m_plugin->manifest().folder).path(), m_plugin->manifest().id,
                                   Spaces::bookId(*library(), static_cast<qint64>(book))};
    if (!PluginMarks::write(place, section, kept)) {
        fail(u"The marks can't be kept."_s);
        return 0;
    }
    emit m_plugin->marksChanged();
    return static_cast<int>(kept.size());
}

QString ScriptReading::listMarks(double book, int section) {
    const std::unique_ptr<Document> document = markable(book, section);
    if (!document)
        return {};
    // Reading gives a book no global id: one without has no marks.
    const PluginMarks::Place place{QFileInfo(m_plugin->manifest().folder).path(), m_plugin->manifest().id,
                                   Spaces::globalId(*library(), u"book"_s, static_cast<qint64>(book))};
    const QList<PluginMarks::Mark> marks = PluginMarks::read(place, section);
    QList<int> places(marks.size(), 0);
    if (!marks.isEmpty())
        for (const PluginMarkMatch::Found &found : PluginMarkMatch::find(document->text(section), marks))
            ++places[found.mark];
    QJsonArray list;
    for (qsizetype i = 0; i < marks.size(); ++i)
        list << QJsonObject{{"text", marks.at(i).text},
                            {"tooltip", marks.at(i).tooltip},
                            {"before", marks.at(i).before},
                            {"after", marks.at(i).after},
                            {"places", places.at(i)}};
    return compact(list);
}

void ScriptReading::clearMarks(double book) {
    const QString plugins = QFileInfo(m_plugin->manifest().folder).path();
    const QString plugin = m_plugin->manifest().id;
    bool cleared = false;
    if (book == 0) {
        cleared = PluginMarks::forget(plugins, plugin);
    } else {
        const Library *library = this->library();
        const auto id = static_cast<qint64>(book);
        if (!library || !library->book(id)) {
            fail(u"There is no book %1 in the library."_s.arg(id));
            return;
        }
        const QString global = Spaces::globalId(*library, u"book"_s, id);
        cleared = global.isEmpty() || PluginMarks::clear({plugins, plugin, global});
    }
    if (!cleared)
        fail(u"The marks can't be removed."_s);
    emit m_plugin->marksChanged();
}

QString ScriptReading::style(double book) {
    const Library *library = this->library();
    const auto id = static_cast<qint64>(book);
    if (!library || !library->book(id)) {
        fail(u"There is no book %1 in the library."_s.arg(id));
        return {};
    }
    return compact(StyleProfile::toJson(StyleProfile::of(Graph::ofReader(*library, id), id)));
}

QString ScriptReading::authorStyle(const QString &author, const QString &tenant) {
    const Library *library = this->library();
    if (!library)
        return u"null"_s;
    if (tenant.isEmpty())
        return compact(StyleProfile::ofAuthor(Graph::ofLibrary(*library), author));
    const auto chosen = Tenancy::chosen(*library, tenant);
    if (!chosen) {
        fail(chosen.error());
        return {};
    }
    return compact(StyleProfile::ofAuthor(Graph::forTenant(*library, *chosen), author));
}
