#pragma once

#include <QHash>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <optional>

#include "graph.h"
#include "graphcontext.h"
#include "graphcut.h"
#include "shelfkit/quick/graphdrawing.h"

class Backend;

// Says that the knowledge graph changed, to every view of it that is open.
// Whatever writes to the graph (the AI noting what was read, a plugin, a
// view's own editing) calls GraphFeed::announce() when it is done, from any
// thread, and the views read the graph again.
class GraphFeed : public QObject {
    Q_OBJECT

public:
    static GraphFeed *instance();
    static void announce();

signals:
    void changed();
};

// The knowledge graph as one view of it browses it: which graph is shown (a
// scope, a book, a series), around which node and how far, with which kinds
// left out; the node that is selected and everything known of it; and where
// each node is in the picture. The picture and the list beside it are two
// faces of the same rows, so what is selected in one is selected in the other.
// To the picture it is a GraphDrawing: the things as nodes and the relations
// as edges, which is all the canvas and the layout are told of them.
//
// A book's graph is never ahead of its reader: it is asked for up to the
// place the reader is at, and nothing here (the search, a node's relations,
// what is around a node) looks past what that returned.
class GraphBrowser : public shelfkit::GraphDrawing {
    Q_OBJECT
    // The Backend whose library is browsed. Not called `backend`, so a view
    // can bind it to the window's `backend` without meaning this property.
    Q_PROPERTY(QObject *source READ backend WRITE setBackend NOTIFY backendChanged)
    // The tenant of the graph (ADR 0003) whose part is read, by its global id
    // (Tenant::globalId), as GraphTenants chose it; empty for none, which
    // reads the tenant of the book or the collection shown, or else
    // Tenancy::preferred's (graph()). Every reader the browser asks keeps to it (#95).
    Q_PROPERTY(QString tenant READ tenant WRITE setTenant NOTIFY changed)
    // What is shown: "scope", "book" or "series", and which one.
    Q_PROPERTY(QString showing READ showing NOTIFY changed)
    Q_PROPERTY(QString scope READ scope NOTIFY changed)
    Q_PROPERTY(qint64 bookId READ bookId NOTIFY changed)
    Q_PROPERTY(QString series READ series NOTIFY changed)
    // The collection (library.h) whose books' graphs are shown, laid over
    // each other as a series' are: "only this collection".
    Q_PROPERTY(QString collection READ collection NOTIFY changed)
    // The book's title, for a book's graph.
    Q_PROPERTY(QString bookTitle READ bookTitle NOTIFY changed)
    // Whether the graph stops at a place in the book: it is being read.
    Q_PROPERTY(bool bounded READ bounded NOTIFY changed)
    Q_PROPERTY(int nodeCount READ nodeCount NOTIFY changed)
    Q_PROPERTY(int edgeCount READ edgeCount NOTIFY changed)
    // How many nodes there are before the filters, and whether any of them
    // is something a book told rather than the library's own (a book, an
    // author, a series, a tag).
    Q_PROPERTY(int knownCount READ knownCount NOTIFY changed)
    // A whole scope, or what is around its centre, is cut at a limit: how
    // many things and relations there are in what it was cut from, and how
    // the ones shown were picked ("connected", "nearest"; "" when it is whole).
    // Only the connections between books, cut at a limit, is "across":
    // wholeEdges counts the connections there are, acrossCount those shown.
    Q_PROPERTY(int wholeCount READ wholeCount NOTIFY changed)
    Q_PROPERTY(int wholeEdges READ wholeEdges NOTIFY changed)
    Q_PROPERTY(QString cut READ cut NOTIFY changed)
    Q_PROPERTY(int acrossCount READ acrossCount NOTIFY changed)
    // Whether more of the connections between books can be shown (showMoreAcross).
    Q_PROPERTY(bool moreAcross READ moreAcross NOTIFY changed)
    // In a book's graph cut off at the reader's place: how many things are
    // known of it beyond that place.
    Q_PROPERTY(int hiddenCount READ hiddenCount NOTIFY changed)
    // Of the book shown, the furthest its reader got, past which what is
    // known of it gives away what happens: {bookId, section, fraction}, or
    // empty for a book without spoilers (read to its end, or never opened).
    Q_PROPERTY(QVariantMap spoilersAfter READ spoilersAfter NOTIFY changed)
    Q_PROPERTY(bool storied READ storied NOTIFY changed)
    // The kinds there are, each {kind, count, shown}, in the order they are
    // always listed in.
    Q_PROPERTY(QVariantList kinds READ kinds NOTIFY changed)
    // The nodes as rows, by kind and then by name: {id, kind, name, summary, links}.
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    // The graphs there are: [{scope, things}], the general one first.
    Q_PROPERTY(QVariantList scopes READ scopes NOTIFY changed)
    // The books something is known of: [{bookId, title, series, things}].
    Q_PROPERTY(QVariantList books READ books NOTIFY changed)
    Q_PROPERTY(bool onlyAsked READ onlyAsked WRITE setOnlyAsked NOTIFY changed)
    // Beyond this book: whether a book's graph also shows, as a ring around
    // it, what its things connect to in other books, and how many such
    // things there are to show.
    Q_PROPERTY(bool beyond READ beyond WRITE setBeyond NOTIFY changed)
    Q_PROPERTY(int beyondCount READ beyondCount NOTIFY changed)
    // In the library's graph: only the connections between books, and the
    // books they join.
    Q_PROPERTY(bool onlyAcross READ onlyAcross WRITE setOnlyAcross NOTIFY changed)
    // How many edges away from the node in the centre is shown; 0 for all of it.
    Q_PROPERTY(int depth READ depth WRITE setDepth NOTIFY changed)
    Q_PROPERTY(qint64 centre READ centre NOTIFY changed)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY changed)
    Q_PROPERTY(qint64 selected READ selected WRITE select NOTIFY selectedChanged)
    // Everything known of the selected node; empty when there is none. What
    // lies past the reader's furthest place in a book is apart, in "ahead",
    // and in nothing else: not the summary, the names, the places it was
    // met at or its relations.
    Q_PROPERTY(QVariantMap details READ details NOTIFY selectedChanged)
    Q_PROPERTY(bool settling READ settling NOTIFY settlingChanged)
    // How much wider than tall the picture is laid out, which its view
    // says: about 1.6 for a window, 0.7 for a pane beside the page.
    Q_PROPERTY(double aspect READ aspect WRITE setAspect NOTIFY aspectChanged)

public:
    // The kinds Omabook itself makes, in the order they are listed in.
    static QStringList knownKinds();

    struct Shown {
        GraphNode node;
        int links = 0;
        // Of the ring: a thing of another book, with the book it is from
        // (0 and nothing for one that is in no book, or is a book itself).
        // Of a graph someone shared, whose it is (GraphLayers::from).
        bool outer = false;
        qint64 fromBook = 0;
        QString from;
    };
    struct Link {
        int from = 0, to = 0; // rows of shown()
        GraphEdge edge;
    };

    explicit GraphBrowser(QObject *parent = nullptr);

    QObject *backend() const;
    void setBackend(QObject *backend);
    // Tests work on a library of their own, without a backend.
    void setLibrary(const Library *library);

    QString showing() const {
        return m_what == What::Book ? "book" : m_what == What::Series ? "series" : m_what == What::Collection ? "collection" : "scope";
    }
    QString tenant() const noexcept { return m_tenant; }
    // Another tenant is another graph: read again, and brought into view whole.
    void setTenant(const QString &tenant) {
        if (tenant == m_tenant)
            return;
        m_tenant = tenant;
        load(false);
        emit reframed();
    }
    QString scope() const noexcept { return m_scope; }
    qint64 bookId() const { return m_what == What::Book ? m_bookId : 0; }
    QString series() const { return m_what == What::Series ? m_series : QString(); }
    QString collection() const { return m_what == What::Collection ? m_series : QString(); }
    QString bookTitle() const noexcept { return m_bookTitle; }
    bool bounded() const { return m_what == What::Book && m_upTo.has_value(); }
    int nodeCount() const noexcept { return int(m_shown.size()); }
    int edgeCount() const noexcept { return int(m_links.size()); }
    int knownCount() const noexcept { return m_knownCount; }
    int wholeCount() const noexcept { return m_wholeCount; }
    int wholeEdges() const noexcept { return m_wholeEdges; }
    QString cut() const { return m_cut; }
    // The connections between books shown.
    int acrossCount() const;
    bool moreAcross() const noexcept { return m_cut == "across" && m_acrossLimit < acrossMost; }
    // Shows another acrossStep of the connections between books, up to acrossMost.
    Q_INVOKABLE void showMoreAcross();
    int hiddenCount() const noexcept { return m_hiddenCount; }
    // Shows all that is known of the book, past the reader's place too.
    Q_INVOKABLE void showWhole();
    QVariantMap spoilersAfter() const;
    // Opens (or closes again) what lies ahead of the reader for one node,
    // for as long as the program runs; the details then hold it as "ahead".
    Q_INVOKABLE void showAhead(qint64 node, bool shown = true);
    bool storied() const noexcept { return m_storied; }
    QVariantList kinds() const noexcept { return m_kinds; }
    QVariantList rows() const noexcept { return m_rows; }
    QVariantList scopes() const;
    QVariantList books() const;
    bool onlyAsked() const noexcept { return m_onlyAsked; }
    void setOnlyAsked(bool only);
    bool beyond() const noexcept { return m_beyond; }
    void setBeyond(bool beyond);
    int beyondCount() const noexcept { return m_beyondCount; }
    bool onlyAcross() const noexcept { return m_onlyAcross; }
    void setOnlyAcross(bool only);
    int depth() const noexcept { return m_depth; }
    void setDepth(int depth);
    qint64 centre() const noexcept { return m_centre; }
    bool canGoBack() const { return !m_history.isEmpty(); }
    qint64 selected() const override { return m_selected; }
    QVariantMap details() const noexcept { return m_details; }
    double aspect() const noexcept { return m_aspect; }
    void setAspect(double aspect);

    // A whole scope: "" for everything read, "world:…" for a world of its own.
    Q_INVOKABLE void showScope(const QString &scope = {});
    // What is known of one book, as far as it was read: all of it when it
    // is finished, else up to where the reader left it.
    Q_INVOKABLE void showBook(qint64 bookId);
    // The same for the book that is open, up to the place on the page.
    Q_INVOKABLE void showBookUpTo(qint64 bookId, int section, double fraction);
    // Every book of a series, each as far as it was read.
    Q_INVOKABLE void showSeries(const QString &series);
    // The books of a collection, by its name.
    Q_INVOKABLE void showCollection(const QString &collection);
    // Reads the graph again, keeping what is shown and where it is.
    Q_INVOKABLE void refresh();

    Q_INVOKABLE void select(qint64 node);
    // Selects a node wherever it is: one that the filters hide is shown
    // again, and one further off becomes the centre.
    Q_INVOKABLE void jumpTo(qint64 node);
    // The nearest node along an edge towards "left", "right", "up" or
    // "down" of the selected one; any node that way when no edge leads there.
    Q_INVOKABLE void step(const QString &direction);
    // The next or the previous row.
    Q_INVOKABLE void advance(int by);
    // Makes the selected node the centre and shows what is around it.
    Q_INVOKABLE void recentre();
    // Back to what was shown before the last recentring; false when there is nothing to go back to.
    Q_INVOKABLE bool back();
    Q_INVOKABLE void setKindShown(const QString &kind, bool shown);
    Q_INVOKABLE void showEveryKind();
    // The nodes going by these words, the best match first: [{id, kind, name, summary}].
    Q_INVOKABLE QVariantList find(const QString &words) const;

    // A thing's name and summary as the graph has them now, for the edit sheet
    // to compare with what it showed (#249); empty when the thing isn't there.
    Q_INVOKABLE QVariantMap stored(qint64 node) const {
        const auto found = library() ? graph().node(node) : std::nullopt;
        return found ? QVariantMap{{QStringLiteral("name"), found->name}, {QStringLiteral("summary"), found->summary}} : QVariantMap();
    }

    // Editing by hand. Each says whether it worked.
    Q_INVOKABLE bool edit(qint64 node, const QString &name, const QString &summary);
    Q_INVOKABLE bool merge(qint64 keep, qint64 other);
    Q_INVOKABLE bool remove(qint64 node);
    Q_INVOKABLE bool unlink(qint64 edge);
    // Adds a thing (or finds the one of that kind and name), relates the
    // selected node to it when a relation is given, and selects it.
    Q_INVOKABLE qint64 add(const QString &kind, const QString &name, const QString &summary, const QString &relation);

    // What is shown, as Omabook knows it: the things and the relations among them.
    const QList<Shown> &shown() const noexcept { return m_shown; }
    const QList<Link> &links() const noexcept { return m_links; }
    // For the picture (GraphDrawing): the same, row for row, in its plain terms.
    const QList<Node> &nodes() const override { return m_nodes; }
    const QList<Edge> &edges() const override { return m_edges; }
    int rowOf(qint64 node) const override { return m_index.value(node, -1); }
    const QList<int> &beside(int row) const override { return m_beside.at(row); }
    // The centre, once only what is around it is shown.
    qint64 around() const override { return m_depth > 0 ? m_centre : 0; }
    const QPainterPath &glyph(const QString &kind) const override;

signals:
    void backendChanged();
    void aspectChanged();

private:
    // A collection is shown the way a series is, by its name in m_series.
    enum class What { Scope, Book, Series, Collection };
    // What was shown, to go back to: which graph, around what, how far.
    struct Visit {
        qint64 centre = 0;
        int depth = 0;
        qint64 selected = 0;
        What what = What::Scope;
        QString scope, series, bookTitle;
        qint64 bookId = 0;
        std::optional<GraphPlace> upTo;
    };
    Visit here() const;
    // The book a thing is from, other than the one shown: its id and title.
    QPair<qint64, QString> bookOf(const GraphNode &node) const;
    // A node as it is shown: of the ring, with the book it is from; of a
    // graph someone shared, with whose it is.
    Shown shownOf(const GraphNode &node, bool outer) const;

    const Library *library() const;
    // The graph as the tenant read sees it (tenant()); every read goes through it.
    // The graph as the window reads it: a relation's note as far as nothing is
    // a spoiler, as the rest of the window goes. In a book's graph the other
    // books tell theirs only as far as each was read, so that a sequel not yet
    // opened says nothing beside the book being read (#347).
    [[nodiscard]] Graph graph() const {
        const GraphKnown open = GraphContext::unspoiled(*library());
        if (m_what != What::Book)
            return ofShown().knowing(open);
        return ofShown().knowing([shown = m_bookId, open, reader = GraphContext::readerKnows(*library())](const GraphPlace &at) {
            return at.bookId == shown ? open(at) : reader(at);
        });
    }
    [[nodiscard]] Graph ofShown() const {
        if (!m_tenant.isEmpty())
            return Graph::forTenant(*library(), Tenant::fromGlobalId(m_tenant));
        if (m_what == What::Book)
            return Graph::ofReader(*library(), m_bookId);
        const auto collection = m_what == What::Collection ? library()->collectionNamed(m_series) : std::nullopt;
        return collection ? Graph::ofCollection(*library(), collection->id) : Graph::ofLibrary(*library());
    }
    // Where a book's reader is, or nothing when the book is finished.
    std::optional<GraphPlace> placeIn(const Book &book) const;
    // What may be shown at all, before the centre and the filters, and how
    // much it was cut from.
    GraphCut allowed() const;
    // Shows what allowed() answered, and keeps how much it was cut from.
    void take(GraphCut base);
    // Nodes as they may be shown without a warning: as far as each book was
    // read (see GraphContext::unspoiled).
    QList<GraphNode> unspoiled(QList<GraphNode> nodes) const;
    void show(What what);
    void load(bool keepPlaces);
    void describe();
    // Says m_shown and m_links to the picture in its terms, each thing starting
    // from where `places` has it; `holdInside` keeps the book's own where they are.
    void say(const QHash<qint64, QPointF> &places, bool holdInside);

    Backend *m_backend = nullptr;
    const Library *m_library = nullptr;
    What m_what = What::Scope;
    QString m_tenant, m_scope, m_series, m_bookTitle;
    qint64 m_bookId = 0;
    std::optional<GraphPlace> m_upTo;
    QSet<QString> m_hidden;
    bool m_onlyAsked = false;
    bool m_beyond = true, m_onlyAcross = false;
    int m_beyondCount = 0;
    // What the book shown connects to in other books, whether shown or not.
    GraphView m_outer;
    QList<qint64> m_ownNodes, m_ownEdges;
    int m_depth = 0;
    qint64 m_centre = 0;
    QList<Visit> m_history;
    qint64 m_selected = 0;

    // The graph before the kinds are filtered, for a node's relations and
    // the search, which the toggles don't narrow.
    GraphView m_base;
    // What m_base was cut from (see GraphCut).
    int m_wholeCount = 0, m_wholeEdges = 0;
    QString m_cut;
    // How many connections between books are loaded at most: a step at a
    // time, as the reader asks, up to what a picture draws quickly (#64
    // measured 2,000 things; a connection brings at most two, and books).
    static constexpr int acrossStep = 300, acrossMost = 900;
    int m_acrossLimit = acrossStep;
    QList<Shown> m_shown;
    QList<Link> m_links;
    QList<Node> m_nodes;
    QList<Edge> m_edges;
    QHash<qint64, int> m_index;
    QList<QList<int>> m_beside;
    QVariantList m_kinds, m_rows;
    QList<qint64> m_order;
    QVariantMap m_details;
    int m_knownCount = 0;
    int m_hiddenCount = 0;
    bool m_storied = false;
    double m_aspect = 1;
    QTimer m_refreshSoon;
};

// Makes the views of the graph known to QML, as `import Omabook`:
// GraphBrowser, GraphCanvas, GraphMark and GraphTenants, and the chronology's
// ChronologyBrowser and ChronologyCanvas (graphtypes.cpp). Safe to call
// more than once.
void registerGraphTypes();
