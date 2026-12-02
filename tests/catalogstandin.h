#pragma once

// A catalog of a test's own for the real binary (mcpharness.h), in place of
// the real ones, so that nothing asks a site: a metadata plugin in the
// machine's plugin folder, as the tests of a book looked up by its ISBN have
// it (isbnlookup_tests.cpp, #380).

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "mcpharness.h"

namespace CatalogStandIn {

// What the catalog answers when asked for an ISBN (13 digits), as a plugin
// prints it; or, with a title, when asked for exactly that title and no ISBN (#398).
struct Answer {
    QString isbn;
    QByteArray answer;
    QString title = {};
};

// Switches Omabook's own catalogs and Calibre's off on the machine: they would ask the real sites.
inline void noRealCatalogs(const McpHarness::Machine &machine) {
    QJsonObject off;
    for (const char *plugin : {"builtin:Open Library", "builtin:Google Books", "builtin:Apple Books", "builtin:Crossref",
                               "builtin:Goodreads", "builtin:Hardcover", "calibre"})
        off.insert(plugin, false);
    Fixtures::write(machine.dir.filePath("home/.config/omabook/config.json"),
                    QJsonDocument(QJsonObject{{"ai_provider", "off"}, {"plugins", off}}).toJson());
}

// The catalog: a program that writes down the details it was asked with and
// answers by the ISBN in them, with no candidate for any other.
[[nodiscard]] inline bool catalog(const McpHarness::Machine &machine, const QString &name, const QList<Answer> &answers) {
    const QString folder = machine.dir.filePath("home/.config/omabook/plugins/" + name);
    QByteArray body = "asked=$(cat)\necho \"$asked\" >> '" + machine.dir.filePath(name + ".asked").toUtf8() + "'\ncase \"$asked\" in\n";
    for (const Answer &answer : answers) {
        const QByteArray asked = answer.title.isEmpty() ? "\"isbn\":\"" + answer.isbn.toUtf8() : "\"title\":\"" + answer.title.toUtf8();
        body += "*'" + asked + "\"'*) echo '" + answer.answer + "' ;;\n";
    }
    body += "*) echo '{\"candidates\": []}' ;;\nesac\n";
    if (!QDir().mkpath(folder) || Fixtures::script(folder + "/lookup", body).isEmpty())
        return false;
    Fixtures::write(
        folder + "/plugin.json",
        QJsonDocument(QJsonObject{{"name", name}, {"fields", QJsonArray{"title"}}, {"command", QJsonArray{folder + "/lookup"}}}).toJson());
    // A program written into the folder waits to be approved.
    return machine.omabook({"plugin", "enable", name, "--yes"}).code == 0;
}

// The ISBNs the catalog was asked for, in the order it was asked (empty for each time it was asked by a title).
[[nodiscard]] inline QStringList askedOf(const McpHarness::Machine &machine, const QString &name) {
    QStringList isbns;
    QFile file(machine.dir.filePath(name + ".asked"));
    if (file.open(QIODevice::ReadOnly))
        for (const QByteArray &line : file.readAll().split('\n'))
            if (!line.trimmed().isEmpty())
                isbns << QJsonDocument::fromJson(line).object().value("isbn").toString();
    return isbns;
}

} // namespace CatalogStandIn
