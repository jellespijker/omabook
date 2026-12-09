// The graph as others read it (graph.h): as JSON, and as the files other
// tools read.

#include <QJsonArray>
#include <QJsonDocument>

#include "graph.h"

namespace {

QJsonObject momentJson(const GraphMoment &moment) {
    QJsonObject object{{"book", moment.place.bookId}, {"section", moment.place.section}, {"fraction", moment.place.fraction}};
    if (!moment.anchor.isEmpty())
        object.insert("anchor", moment.anchor);
    return object;
}

[[nodiscard]] QString xml(const QString &text) { return text.toHtmlEscaped(); }
// A string literal for Cypher and DOT, which escape alike.
[[nodiscard]] QString quoted(QString text) { return "\"" + text.replace('\\', "\\\\").replace('"', "\\\"").replace('\n', "\\n") + "\""; }

} // namespace

QJsonObject GraphNode::toJson() const {
    QJsonObject object{{"id", id}, {"kind", kind}, {"name", name}};
    if (!scope.isEmpty())
        object.insert("scope", scope);
    if (!summary.isEmpty())
        object.insert("summary", summary);
    if (!data.isEmpty())
        object.insert("data", data);
    if (bookId > 0)
        object.insert("book", bookId);
    return object;
}

QJsonObject GraphFact::toJson() const {
    QJsonObject object{{"id", id}, {"node", node}, {"kind", kind}, {"value", value}};
    if (revealed.place.bookId > 0)
        object.insert("revealed", momentJson(revealed));
    return object;
}

QJsonObject GraphReveal::toJson() const {
    QJsonObject object{{"what", what}, {"text", text}};
    if (revealed.place.bookId > 0)
        object.insert("revealed", momentJson(revealed));
    if (what == "relation") {
        object.insert("edge", edge);
        object.insert("other", other);
        object.insert("other_name", otherName);
        object.insert("outgoing", outgoing);
    }
    if (!link.isEmpty())
        object.insert("link", link);
    return object;
}

QJsonObject GraphEdge::toJson() const {
    QJsonObject object{{"id", id}, {"source", source}, {"target", target}, {"kind", kind}};
    if (!note.isEmpty())
        object.insert("note", note);
    if (learned.bookId > 0)
        object.insert("learned", momentJson({learned, anchor}));
    if (across())
        object.insert("across", true);
    return object;
}

QJsonObject GraphView::toJson() const {
    QJsonArray nodeArray;
    QJsonArray edgeArray;
    for (const GraphNode &node : nodes)
        nodeArray << node.toJson();
    for (const GraphEdge &edge : edges)
        edgeArray << edge.toJson();
    return {{"nodes", nodeArray}, {"edges", edgeArray}};
}

QByteArray GraphView::exported(const QString &format) const {
    QString out;
    if (format == "json")
        return QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
    if (format == "graphml") {
        out = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<graphml xmlns=\"http://graphml.graphdrawing.org/xmlns\">\n"
              "  <key id=\"kind\" for=\"all\" attr.name=\"kind\" attr.type=\"string\"/>\n"
              "  <key id=\"name\" for=\"node\" attr.name=\"name\" attr.type=\"string\"/>\n"
              "  <key id=\"summary\" for=\"node\" attr.name=\"summary\" attr.type=\"string\"/>\n"
              "  <graph edgedefault=\"directed\">\n";
        for (const GraphNode &node : nodes)
            out += QString("    <node id=\"n%1\"><data key=\"kind\">%2</data><data key=\"name\">%3</data>"
                           "<data key=\"summary\">%4</data></node>\n")
                       .arg(node.id)
                       .arg(xml(node.kind), xml(node.name), xml(node.summary));
        for (const GraphEdge &edge : edges)
            out += QString("    <edge source=\"n%1\" target=\"n%2\"><data key=\"kind\">%3</data></edge>\n")
                       .arg(edge.source)
                       .arg(edge.target)
                       .arg(xml(edge.kind));
        out += "  </graph>\n</graphml>\n";
    } else if (format == "dot") {
        out = "digraph omabook {\n";
        for (const GraphNode &node : nodes)
            out += QString("  n%1 [label=%2];\n").arg(node.id).arg(quoted(node.name + "\n(" + node.kind + ")"));
        for (const GraphEdge &edge : edges)
            out += QString("  n%1 -> n%2 [label=%3];\n").arg(edge.source).arg(edge.target).arg(quoted(edge.kind));
        out += "}\n";
    } else if (format == "cypher") {
        // One statement each, so it can be pasted into Neo4j as it is.
        for (const GraphNode &node : nodes)
            out += QString("MERGE (n:Thing {omabook: %1}) SET n.kind = %2, n.name = %3, n.summary = %4;\n")
                       .arg(node.id)
                       .arg(quoted(node.kind), quoted(node.name), quoted(node.summary));
        for (const GraphEdge &edge : edges)
            out += QString("MATCH (a:Thing {omabook: %1}), (b:Thing {omabook: %2}) MERGE (a)-[:RELATES {kind: %3}]->(b);\n")
                       .arg(edge.source)
                       .arg(edge.target)
                       .arg(quoted(edge.kind));
    } else {
        return {};
    }
    return out.toUtf8();
}
