#pragma once

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <optional>
#include <utility>

#include "graph.h"

// What a model reading a book's text again leaves as it is (#318, ADR 0018):
// what a person added, changed, merged or removed by hand. It is asked by a
// graph that keeps to it (Graph::keeping) before anything is written there:
//
// - a thing, fact or relation the log says was taken away isn't made again,
//   nor a thing put back in a book it was taken out of; between two things a
//   relation was removed from, no other is made;
// - what was written by hand of a thing stays its latest word, and a branch
//   of a timeline stays as it is, said yes or no to;
// - with Additions, nothing that is there is changed at all: only what is
//   missing is added. With Again (`graph build --again`), a summary the model
//   gave before may be given anew.
//
// A merge needs no word of its own: the name of what was folded in is one of
// the kept thing's, which is how it is found again.
class GraphKeep {
public:
    enum class Mode : std::uint8_t { Additions, Again };

    // What Graph::upsert and Graph::link are asked to write.
    struct Thing {
        QString scope, kind, name, summary;
        QJsonObject data;
        std::optional<GraphPlace> seen;
        QString anchor;
        std::optional<GraphMoment> revealed;
    };
    struct Relation {
        qint64 source = 0, target = 0;
        QString kind, note;
        std::optional<GraphPlace> learned;
        QString anchor;
    };

    GraphKeep(const Library &library, qint64 book, Mode mode);

    // Reads what was removed again: before each answer is laid in, so what a
    // person removes while the model reads is kept removed too.
    void look();

    // Writes through `graph` what of these may be written.
    [[nodiscard]] qint64 upsert(Graph graph, Thing thing);
    [[nodiscard]] qint64 link(Graph graph, const Relation &relation) const;
    // Whether a fact of this kind may be learned of a thing.
    [[nodiscard]] bool admits(const Graph &graph, qint64 node, const QString &kind, const QString &value) const;

private:
    [[nodiscard]] bool gone(const Graph &graph, const Thing &thing) const;
    [[nodiscard]] bool removedFact(const QString &node, const QString &kind, const QString &value) const;
    // Of a thing that was there before this reading: what of `thing` it still takes.
    void trim(const Graph &graph, qint64 id, Thing &thing) const;

    const Library *m_library;
    QString m_book;          // its global id
    QSet<QString> m_bookIds; // of it and the others of its series
    Mode m_mode;
    QSet<qint64> m_made; // the things this reading made: its own to go on with
    QSet<QString> m_goneIds, m_goneNames, m_goneFacts, m_unseen;
    QSet<std::pair<QString, QString>> m_gonePairs;
};
