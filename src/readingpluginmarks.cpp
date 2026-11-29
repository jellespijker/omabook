#include "readingpluginmarks.h"

#include <QTextDocument>
#include <algorithm>
#include <ranges>

#include "backend.h"
#include "reader.h"
#include "scriptplugins.h"
#include "spaces.h"
#include "textgeometry.h"

using namespace Qt::StringLiterals;

ReadingPluginMarks::ReadingPluginMarks(Reader *reader) : QObject(reader), m_reader(reader) {
    connect(m_reader, &Reader::bookChanged, this, &ReadingPluginMarks::load);
    if (const ScriptPlugins *scripts = m_reader->backend()->scripts()) {
        connect(scripts, &ScriptPlugins::changed, this, &ReadingPluginMarks::load);
        connect(scripts, &ScriptPlugins::marksChanged, this, &ReadingPluginMarks::load);
    }
}

// The marks of the open book, of the plugins that are running.
void ReadingPluginMarks::load() {
    const Library *library = m_reader->isOpen() ? m_reader->library() : nullptr;
    const ScriptPlugins *scripts = m_reader->backend()->scripts();
    QList<Shown> shown;
    const qint64 book = library ? m_reader->bookId() : 0;
    // A book that has no global id yet was never marked; reading gives it none.
    const QString global = book > 0 ? Spaces::globalId(*library, u"book"_s, book) : QString();
    if (scripts && !global.isEmpty()) {
        for (const QString &id : PluginMarks::marking(scripts->folder())) {
            const ScriptPlugin *running = scripts->plugin(id);
            if (!running)
                continue;
            Shown one{id, running->manifest().name, PluginMarks::read({scripts->folder(), id, global})};
            if (!one.sections.isEmpty())
                shown.append(std::move(one));
        }
    }
    if (shown == m_plugins && book == m_book)
        return;
    m_plugins = std::move(shown);
    m_book = book;
    m_found.clear();
    emit changed();
}

const QList<ReadingPluginMarks::Place> &ReadingPluginMarks::places(const QTextDocument &document) {
    const int section = m_reader->section();
    Found &found = m_found[&document];
    if (found.document == &document && found.section == section)
        return found.places;
    found = {&document, section, {}};
    // A text set anew, with other soft hyphens say, has its places elsewhere.
    connect(
        &document, &QTextDocument::contentsChanged, this, [this, shown = &document] { m_found.remove(shown); }, Qt::SingleShotConnection);
    if (std::ranges::none_of(m_plugins, [section](const Shown &one) { return one.sections.contains(section); }))
        return found.places;
    const QString text = document.toPlainText();
    for (qsizetype plugin = 0; plugin < m_plugins.size(); ++plugin) {
        const QList<PluginMarks::Mark> marks = m_plugins.at(plugin).sections.value(section);
        for (const PluginMarkMatch::Found &one : PluginMarkMatch::find(text, marks))
            found.places.append({one, plugin});
    }
    return found.places;
}

QVariantList ReadingPluginMarks::notes(const QList<Place> &places, int section) const {
    QVariantList notes;
    for (const Place &place : places) {
        const Shown &from = m_plugins.at(place.plugin);
        const QVariantMap note{{"plugin", from.name}, {"tooltip", from.sections.value(section).at(place.found.mark).tooltip}};
        // The same said of two words selected together is said once.
        if (!notes.contains(note))
            notes << note;
    }
    return notes;
}

QVariantList ReadingPluginMarks::rects(QQuickTextDocument *chapter) {
    const QTextDocument *document = chapter ? chapter->textDocument() : nullptr;
    QVariantList rects;
    if (!document)
        return rects;
    // Words two marks share are underlined once.
    std::pair<qsizetype, qsizetype> last{-1, -1};
    for (const Place &place : places(*document)) {
        const std::pair span{place.found.start, place.found.start + place.found.length};
        if (span == last)
            continue;
        last = span;
        for (const QRectF &rect : TextGeometry::rects(*document, static_cast<int>(span.first), static_cast<int>(span.second)))
            rects << rect;
    }
    return rects;
}

QVariantMap ReadingPluginMarks::at(QQuickTextDocument *chapter, int position, double x, double y) {
    const QTextDocument *document = chapter ? chapter->textDocument() : nullptr;
    if (!document)
        return {};
    QList<Place> under;
    QRectF on;
    // The position is between two characters: a place that holds either may be under the point.
    for (const Place &place : places(*document)) {
        const qsizetype start = place.found.start;
        const qsizetype end = start + place.found.length;
        if (position < start || position > end)
            continue;
        const QList<QRectF> lines = TextGeometry::rects(*document, static_cast<int>(start), static_cast<int>(end));
        // positionAt answers the nearest place even beside the text.
        const auto line = std::ranges::find_if(lines, [x, y](const QRectF &rect) { return rect.adjusted(-2, -2, 2, 2).contains(x, y); });
        if (line == lines.end())
            continue;
        if (under.isEmpty())
            on = *line;
        under << place;
    }
    if (under.isEmpty())
        return {};
    return {{"notes", notes(under, m_reader->section())}, {"rect", on}};
}

QVariantList ReadingPluginMarks::within(QQuickTextDocument *chapter, int start, int end) {
    const QTextDocument *document = chapter ? chapter->textDocument() : nullptr;
    if (!document || end <= start)
        return {};
    QList<Place> touched;
    std::ranges::copy_if(places(*document), std::back_inserter(touched), [start, end](const Place &place) {
        return place.found.start < end && place.found.start + place.found.length > start;
    });
    return notes(touched, m_reader->section());
}
