#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QtTypes>

// A thing's question from the reference works (#451), on its details in the
// graph: each work that found several pages by its name, with those pages,
// for the person to say which it is, or that it is none of them. What
// `omabook graph lookup` and its MCP tools do (ReferenceOps), in the window.
// A page chosen is read again from its work beside the window, never holding
// it up; the graph is read again when it is placed (GraphFeed).
class ReferenceChoice : public QObject {
    Q_OBJECT
    // The Backend whose library this is.
    Q_PROPERTY(QObject *source READ source WRITE setSource NOTIFY sourceChanged)
    // The thing shown.
    Q_PROPERTY(qint64 thing READ thing WRITE setThing NOTIFY thingChanged)
    // What waits on it: [{work, title, candidates: [{id, title, link}]}], one for each work.
    Q_PROPERTY(QVariantList waiting READ waiting NOTIFY waitingChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // Why the last choice came to nothing; empty when it didn't.
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)

public:
    explicit ReferenceChoice(QObject *parent = nullptr);

    QObject *source() const { return m_source; }
    void setSource(QObject *source);
    qint64 thing() const noexcept { return m_thing; }
    void setThing(qint64 thing);
    QVariantList waiting() const { return m_waiting; }
    bool busy() const noexcept { return m_busy; }
    QString problem() const { return m_problem; }

    // The page `id` of `work` is the thing: its claims are placed.
    Q_INVOKABLE void pick(const QString &work, const QString &id);
    // It is none of the pages of `work`.
    Q_INVOKABLE bool refuse(const QString &work);

signals:
    void sourceChanged();
    void thingChanged();
    void waitingChanged();
    void busyChanged();
    void problemChanged();

private:
    // Reads what waits on the thing again.
    void read();
    // Says what went wrong, if anything did, and has the graph read again.
    bool done(const QString &problem);

    QPointer<QObject> m_source;
    qint64 m_thing = 0;
    QVariantList m_waiting;
    bool m_busy = false;
    QString m_problem;
};
