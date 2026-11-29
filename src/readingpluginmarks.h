#pragma once

#include <QHash>
#include <QList>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QQuickTextDocument>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include "pluginmarkmatch.h"
#include "pluginmarks.h"

class Reader;
class QTextDocument;

// The words the running plugins mark in the open book (PluginMarks, #313), as
// the page shows them: where each is in the chapter a TextEdit shows, to draw
// a line under it, and what is said of the words at a point or of a stretch of
// them. Nothing is written into the text's formats, so marking never moves it
// and never meets the graph's marks (ReadingMarks). A plugin switched off or
// gone marks nothing. A PDF's and a comic's pages have no such text.
class ReadingPluginMarks : public QObject {
    Q_OBJECT

public:
    explicit ReadingPluginMarks(Reader *reader);

    // The rectangles of every marked place of a chapter, one a line it is on.
    Q_INVOKABLE QVariantList rects(QQuickTextDocument *chapter);
    // The marks on the words at a character position that are under the point
    // (in the document's coordinates): {notes: [{plugin, tooltip}], rect: the
    // line of them under the point}; empty where there is none.
    Q_INVOKABLE QVariantMap at(QQuickTextDocument *chapter, int position, double x, double y);
    // What is said of any word from `start` to `end`: [{plugin, tooltip}].
    Q_INVOKABLE QVariantList within(QQuickTextDocument *chapter, int start, int end);

signals:
    // What is marked changed: another book, a plugin marked, was switched or removed.
    void changed();

private:
    struct Shown {
        QString plugin, name;
        QMap<int, QList<PluginMarks::Mark>> sections;
        bool operator==(const Shown &) const = default;
    };
    // A place in a document: whose it is (an index into m_plugins) and its mark there.
    struct Place {
        PluginMarkMatch::Found found;
        qsizetype plugin = 0;
    };
    // The places in one document, kept until its text or the section changes.
    struct Found {
        QPointer<const QTextDocument> document;
        int section = -1;
        QList<Place> places;
    };
    void load();
    const QList<Place> &places(const QTextDocument &document);
    [[nodiscard]] QVariantList notes(const QList<Place> &places, int section) const;

    Reader *m_reader;
    QList<Shown> m_plugins;
    qint64 m_book = 0;
    QHash<const QTextDocument *, Found> m_found;
};
