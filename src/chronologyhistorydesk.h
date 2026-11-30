#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtTypes>
#include <expected>

class ChronologyBrowser;
class Library;

// The event card's date from Wikidata (#321): look the shown event up, take
// one of what was found, or none of them. What is asked of the network and a
// model is asked beside the window, never holding it up.
class ChronologyHistory : public QObject {
    Q_OBJECT
    // The ChronologyBrowser whose events these are.
    Q_PROPERTY(QObject *browser READ browser WRITE setBrowser NOTIFY browserChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // Why the last of these came to nothing; empty when it didn't.
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)

public:
    explicit ChronologyHistory(QObject *parent = nullptr) : QObject(parent) {}

    QObject *browser() const;
    void setBrowser(QObject *browser);
    // Tests work on a library of their own, without a backend.
    void setLibrary(Library *library) { m_library = library; }
    bool busy() const noexcept { return m_busy; }
    QString problem() const { return m_problem; }

    Q_INVOKABLE void lookUp(qint64 event);
    Q_INVOKABLE bool pick(qint64 event, const QString &id);
    Q_INVOKABLE bool refuse(qint64 event);

signals:
    void browserChanged();
    void busyChanged();
    void problemChanged();

private:
    [[nodiscard]] Library *library() const;
    // Says what went wrong, if anything did, and reads the chronology again.
    bool done(const QString &problem);

    QPointer<ChronologyBrowser> m_browser;
    Library *m_library = nullptr;
    bool m_busy = false;
    QString m_problem;
};
