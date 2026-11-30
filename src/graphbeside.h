#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <functional>
#include <memory>

#include "ai.h"
#include "aicall.h"
#include "graphbuilder.h"
#include "library.h"

// Growing the graph for the window (graphbuilder.h): beside the reader,
// without holding it up. It is given the passages read since the graph was last
// built and sends them, a request at a time, to a model of its own; then, with
// the same model, the chapters to describe (graphdescribe.h, #342).
class GraphBuilder : public QObject {
    Q_OBJECT

public:
    using Factory = std::function<std::unique_ptr<AiProvider>(QString *why)>;
    // The library is asked for when an answer arrives, since the window can
    // switch libraries while a request is under way.
    using LibraryNow = std::function<Library *()>;

    // What goes with the passages.
    struct Growth {
        int most = 3; // requests for the text, and as many for descriptions, at most
        // The book is then compared with the other books read, once, in one
        // more request (see GraphLinks).
        bool connect = false;
        bool describes = true;               // false: the graph goes on without descriptions
        QList<GraphBuild::Passage> chapters; // the chapters to describe
    };

    GraphBuilder(Factory factory, LibraryNow library, QObject *parent = nullptr);

    bool busy() const { return m_call != nullptr; }
    // Sends these of a book; what is left waits for the next time. Does
    // nothing while it is already at work.
    void grow(qint64 bookId, const QList<GraphBuild::Passage> &passages, const Growth &growth);
    void grow(qint64 bookId, const QList<GraphBuild::Passage> &passages) { grow(bookId, passages, Growth{}); }
    void cancel();

signals:
    void busyChanged();
    // The graph of a book took in what a request found.
    void grown(qint64 bookId, int nodes, int edges);
    void failed(const QString &error);

private:
    void next();
    // The library the book being grown is in, while it still is.
    [[nodiscard]] Library *holding() const;
    bool connectNow(Library *library);
    bool describeNow(const Library *library);
    void finish(const Library *library, const QString &why);
    void lookUp(const Library *library);

    Factory m_factory;
    LibraryNow m_library;
    QList<GraphBuild::Passage> m_passages; // what was read, for the real events it names
    QString m_root;                        // the library the book is in, by its folder
    qint64 m_bookId = 0;
    QList<QList<GraphBuild::Passage>> m_chunks, m_describe;
    bool m_describes = true;
    bool m_gap = false;     // a chapter was left out: nothing past it is dealt with
    bool m_connect = false; // the connections across books are still to be asked for
    std::unique_ptr<AiCall> m_call;
};
