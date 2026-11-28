// The facts of a book's style profile (#176, styleprofile.h) as the graph
// reads them.

#include "graph.h"
#include "graphrows.h"

#include <QSqlQuery>

using namespace GraphRows;

QList<GraphFact> Graph::styleFacts(qint64 bookId) const {
    QList<GraphFact> facts;
    if (!sees(bookId))
        return facts;
    for (QSqlQuery query = m_library->query(QString("SELECT %1 FROM graph_facts WHERE book_id = ? AND kind IN ('style', 'style.chapter')%2 "
                                                    "ORDER BY id")
                                                .arg(factColumns, andWithin(&TenantFilter::hasFact, u"graph_facts.id")),
                                            {bookId});
         query.next();)
        facts << factFrom(query);
    return facts;
}
