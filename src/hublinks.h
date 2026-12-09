#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <expected>
#include <memory>
#include <utility>

#include "failure.h"

class Person;
class QProcess;

// This computer's links to its person's hubs (#180, ADR 0012), what both the
// command line (`omabook hub add|remove|computers|forget|status <host>`) and the
// window's Hubs panel (#189) call. A computer has one key for its hubs, made
// here the first time (SshKey) and kept in its Omabook data folder; linking
// installs it on the hub, over the person's own ssh, as a key that opens
// nothing but the hub's session (HubComputers), signed by the person
// (`omabook identity`) since a hub takes only its owner's computers. No
// password is ever asked or sent: ssh runs in batch mode.
//
// What the hubs are asked afterwards goes through that key and the session's
// protocol (HubSession): ask() says hello, then the request.
class HubLinks {
public:
    // A session with a hub, held open for one request after another: a sync's
    // many. It ends when this goes.
    class Session {
    public:
        explicit Session(std::unique_ptr<QProcess> ssh);
        ~Session();
        Session(const Session &) = delete;
        Session &operator=(const Session &) = delete;
        Session(Session &&) = delete;
        Session &operator=(Session &&) = delete;

        // The hub's answer to one line, as one line; empty once the session ended.
        [[nodiscard]] QByteArray ask(const QByteArray &line);
        // What ssh said last on its standard error.
        [[nodiscard]] QString said() const;
        // The requests the hub said it takes, in its answer to the hello.
        [[nodiscard]] bool takes(const QString &request) const { return m_takes.contains(request); }
        void greeted(QStringList requests) { m_takes = std::move(requests); }

    private:
        std::unique_ptr<QProcess> m_ssh;
        QStringList m_takes;
    };

    struct Hub {
        QString host;        // as ssh reaches it: "hub", "omabook@hub"
        QString computer;    // this computer's name there
        QString fingerprint; // this computer's key
        QDateTime linked;
    };

    // `folder` holds the key and the list of hubs; `ssh` is the program and
    // its first arguments (a test's stand-in, or options of its own);
    // `person` is the person's key file (the user's when empty), whose former
    // persons say who gave way to whom (HubOwner, #283).
    explicit HubLinks(QString folder = usualFolder(), QStringList ssh = {}, const QString &person = {});

    // <data>/omabook/hubs: the person's own, beside their identity.
    [[nodiscard]] static QString usualFolder();
    [[nodiscard]] QString keyFile() const;
    // What a hub calls this computer unless told: its host name, as a word.
    [[nodiscard]] static QString thisComputer();

    [[nodiscard]] QList<Hub> hubs() const;
    // Whether this computer is linked to a hub at `host`.
    [[nodiscard]] bool isLinked(const QString &host) const;

    // Links this computer, as `computer`, to the hub at `host`: checks that
    // Omabook runs there, installs the key, and opens a session with it.
    [[nodiscard]] std::expected<Hub, Failure> add(const QString &host, const QString &computer, const Person &person);
    // Takes this computer's key off the hub, and the hub off the list; also
    // when the hub has taken the key away already.
    [[nodiscard]] std::expected<Hub, Failure> remove(const QString &host);

    // Takes the key of another of the person's computers, `computer` as the
    // hub calls it, off the hub at `host` (#189): its name, as the hub said it,
    // and the fingerprints of the observers it had added (#335), which stay.
    struct Forgotten {
        QString computer;
        QStringList observers;
    };
    [[nodiscard]] std::expected<Forgotten, Failure> forget(const QString &host, const QString &computer) const;

    // The hub's answer to a request about its observers (#335,
    // HubObserverRequests): refused as ask() is, and when the hub's Omabook
    // has no observers. Adding one is refused too, as linking is, when the hub
    // lets ssh in without keys, as no key could be held to the report there.
    [[nodiscard]] std::expected<QJsonObject, Failure> observers(const QString &host, const QJsonObject &request) const;

    // The hub meant by a command: the one `named`, or when none is, the one
    // this computer is linked to; refused when it is linked to none, or to more than one.
    [[nodiscard]] std::expected<QString, Failure> meant(const QString &named) const;

    // The hub's answer to `request`, through this computer's key; refused
    // when the hub turns it down, or this computer isn't linked to it.
    [[nodiscard]] std::expected<QJsonObject, Failure> ask(const QString &host, const QJsonObject &request) const;
    // The same of a request a hub's Omabook from before it doesn't take: refused as `older` then.
    [[nodiscard]] std::expected<QJsonObject, Failure> ask(const QString &host, const QJsonObject &request, const Failure &older) const;
    // A session with the hub at `host` through this computer's key, its hello
    // said and answered; refused as ask() is.
    [[nodiscard]] std::expected<std::unique_ptr<Session>, Failure> open(const QString &host) const;

private:
    // The answers to hello and then `requests`, after the hello's answer was checked.
    [[nodiscard]] std::expected<QList<QJsonObject>, Failure> exchange(const QString &host, const QList<QJsonObject> &requests) const;
    [[nodiscard]] std::expected<void, Failure> keep(const QList<Hub> &hubs) const;

    QString m_folder;
    QStringList m_ssh;
    QString m_person;
};
