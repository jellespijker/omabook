#pragma once

#include <QFuture>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantMap>
#include <atomic>
#include <functional>
#include <memory>

#include "airegistry.h"
#include "styleprofile.h"

class Library;
class Settings;

// The style profiles the window shows (#176): of the selected book and of an
// author, as far as each was read. A book not measured yet is measured beside
// the window: kept in the graph where the graph has the book, and else only
// for as long as the window lasts, so that looking at a book adds nothing to
// the graph. The model for quick work describes chapters when the person asks.
class StyleDesk : public QObject {
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(StyleDesk)
    // Goes up whenever a profile may read otherwise, for what shows one.
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    // The book being described, 0 for none.
    Q_PROPERTY(qint64 describing READ describing NOTIFY changed)
    // Why the last description stopped short, in the window's words.
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    using LibraryOf = std::function<Library *()>;
    StyleDesk(Settings *settings, LibraryOf library, AiRegistry::Answerer ai, QObject *parent = nullptr);
    ~StyleDesk() override;

    [[nodiscard]] int revision() const noexcept { return m_revision; }
    [[nodiscard]] qint64 describing() const noexcept { return m_describing; }
    [[nodiscard]] QString problem() const { return m_problem; }

    // A book's profile (StyleProfile::toJson) with "state": "none" (nothing
    // to measure it from), "unread", "measuring" or "ready"; "describable"
    // when the model for quick work can be asked for chapters read but not
    // described.
    Q_INVOKABLE QVariantMap book(qint64 bookId);
    // An author's, in a tenant of the graph ("" for the usual one).
    Q_INVOKABLE QVariantMap author(const QString &name, const QString &tenant);
    // Has the chapters read of a book described; one at a time.
    Q_INVOKABLE void describe(qint64 bookId);
    Q_INVOKABLE void stop();

signals:
    void changed();

private:
    // A book's profile, and whether it is being measured now.
    struct Shown {
        StyleProfile::Profile profile;
        bool waiting = false;
    };
    [[nodiscard]] Shown shown(const Library &library, const Graph &graph, qint64 bookId);
    // Measures a book beside the window, once, unless it is kept already.
    bool queue(const Library &library, qint64 bookId);
    void measureNext();
    void bump();

    Settings *m_settings;
    LibraryOf m_library;
    AiRegistry::Answerer m_ai;
    QList<qint64> m_queued;
    // What was measured and not kept, by the book and its files (keyOf).
    QHash<QString, StyleProfile::Measured> m_unkept;
    // What couldn't be measured, by the same, so it isn't tried over and over.
    QSet<QString> m_failed;
    QFuture<void> m_measuring, m_describe;
    std::shared_ptr<std::atomic_bool> m_stop = std::make_shared<std::atomic_bool>(false);
    qint64 m_describing = 0;
    QString m_problem;
    int m_revision = 0;
    bool m_busy = false;
};
