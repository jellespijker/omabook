#include "catalogcommands.h"

#include <QCommandLineParser>
#include <QSaveFile>
#include <cstdio>
#include <expected>
#include <tuple>

#include "catalog.h"
#include "clioutput.h"
#include "library.h"
#include "scriptplugins.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

void describe(QCommandLineParser &parser) {
    parser.setApplicationDescription("Write the library, or the books matching a search, as one file: csv for a spreadsheet, "
                                     "bibtex for references.");
    parser.addHelpOption();
    parser.addOption({"json", "Print the result as JSON."});
    parser.addOption({"library",
                      "Use the library in this folder instead of the current one, for this run only (omabook libraries --use "
                      "changes the one in use; add --create to start a new one there).",
                      "folder"});
    parser.addPositionalArgument("search", "Words to look for, as omabook list takes them.", "[search...]");
    parser.addOption({"format", "csv or bibtex; csv when not given.", "format", "csv"});
    parser.addOption({"output", "Write to this file instead of standard output.", "file"});
}

// The catalog of `books` in `format`: one of Omabook's own, else one a script plugin writes; why not, when neither.
[[nodiscard]] std::expected<QByteArray, QString> made(const Library &library, const QList<Book> &books, const QString &format) {
    QByteArray catalog = Catalog::make(books, format);
    if (!catalog.isNull())
        return catalog;
    Settings settings;
    CommandScripts scripts(&settings, library.root());
    const QStringList added = scripts.plugins().catalogFormats();
    if (!added.contains(format))
        return std::unexpected(u"There is no catalog format "_s + format + u"; use csv or bibtex"_s
                               + (added.isEmpty() ? QString() : u", or one a plugin adds: "_s + added.join(", "_L1)) + u"."_s);
    QString error;
    catalog = scripts.plugins().makeCatalog(format, books, &error);
    if (catalog.isNull())
        return std::unexpected(error);
    return catalog;
}

} // namespace

int runCatalogCli(const QStringList &arguments) {
    QCommandLineParser parser;
    describe(parser);
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = "omabook catalog";
    parser.process(rest);
    Library library(parser.isSet("library") ? parser.value("library") : Settings().libraryPath());
    library.onBringingUpToDate([](const QString &said) { CliOutput::print(stderr, said); });
    if (QString error; !library.open(&error))
        return CliOutput::fail(error);
    const auto catalog = made(library, library.books(parser.positionalArguments().join(u' ')), parser.value("format").toLower());
    if (!catalog)
        return CliOutput::fail(catalog.error());
    if (!parser.isSet("output")) {
        std::ignore = fwrite(catalog->constData(), 1, catalog->size(), stdout); // a closed standard output has no one to tell
        return 0;
    }
    QSaveFile file(parser.value("output"));
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(*catalog) != catalog->size() || !file.commit())
        return CliOutput::fail("The catalog can't be written to " + parser.value("output"));
    return 0;
}
