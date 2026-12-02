#include "bookops.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <algorithm>
#include <print>

#include "aicall.h"
#include "airegistry.h"
#include "annotationcontext.h"
#include "calibreplugin.h"
#include "converter.h"
#include "copyops.h"
#include "formats.h"
#include "loans.h"
#include "plugins.h"
#include "prompts.h"
#include "scriptplugins.h"
#include "settings.h"

std::expected<void, Failure> BookOps::checkSection(const Library &library, qint64 id, qint64 section) {
    const auto book = library.book(id);
    const QString format = book ? Formats::openedAs(book->formats) : QString();
    const auto document = format.isEmpty() ? nullptr : Formats::open(library.formatPath(id, format));
    if (document && section >= document->count())
        return std::unexpected(Failure(Failure::Code::SectionPastEnd, {QString::number(document->count() - 1), QString::number(section)}));
    return {};
}

QString BookOps::readableFile(const Library &library, qint64 id, QString *error) {
    const auto book = library.book(id);
    if (!book) {
        *error = QString("There is no book %1 in the library.").arg(id);
        return {};
    }
    for (const QString &format : book->formats)
        if (Formats::readable(format))
            return library.formatPath(id, format);
    *error = book->formats.isEmpty()
                 ? QString("Book %1 has no file in the library, so there is nothing to read.").arg(id)
                 : QString("Book %1 has no format Omabook reads itself; run: omabook convert %1").arg(id);
    return {};
}

std::unique_ptr<Document> BookOps::open(const Library *library, const QString &numberOrFile, QString *error) {
    bool number = false;
    const qint64 id = numberOrFile.toLongLong(&number);
    QString file;
    if (number) {
        if (!library) {
            *error = QString("There is no book %1 in the library.").arg(id);
            return nullptr;
        }
        file = readableFile(*library, id, error);
        if (file.isEmpty())
            return nullptr;
    } else {
        file = QFileInfo(numberOrFile).absoluteFilePath();
        if (!QFileInfo::exists(file)) { // a file, or a folder that is one book
            *error = "There is no book or file called " + numberOrFile + ".";
            return nullptr;
        }
    }
    return Formats::open(file, error);
}

QJsonArray BookOps::find(const Document &document, const QString &words, int limit, bool *more) {
    QJsonArray matches;
    if (more)
        *more = false;
    if (words.isEmpty())
        return matches;
    for (int section = 0; section < document.count(); ++section) {
        const QString text = document.text(section).simplified();
        for (qsizetype at = text.indexOf(words, 0, Qt::CaseInsensitive); at >= 0;
             at = text.indexOf(words, at + words.size(), Qt::CaseInsensitive)) {
            if (limit >= 0 && matches.size() >= limit) {
                if (more)
                    *more = true;
                return matches;
            }
            matches << QJsonObject{{"section", section},
                                   {"snippet", text.mid(qMax<qsizetype>(0, at - 60), words.size() + 120)}};
        }
    }
    return matches;
}

bool BookOps::ask(const AiRequest &request, QString *answer, QString *error, const std::function<void(const QString &)> &piece,
                  QString *note) {
    const Settings settings;
    auto made = AiRegistry::answers(settings);
    if (!made) {
        if (error)
            *error = made.error().text();
        return false;
    }
    std::unique_ptr<AiProvider> provider = std::move(*made);
    AiCall call(std::move(provider));
    QEventLoop loop;
    bool ok = false;
    QObject::connect(&call, &AiCall::delta, &loop, [&piece](const QString &text) {
        if (piece)
            piece(text);
    });
    QObject::connect(&call, &AiCall::done, &loop, [answer, &ok, &loop](const QString &text) {
        *answer = text;
        ok = true;
        loop.quit();
    });
    QObject::connect(&call, &AiCall::failed, &loop, [error, &loop](const Failure &problem) {
        *error = problem.text();
        loop.quit();
    });
    QObject::connect(&call, &AiCall::noted, &loop, [note](const Failure &said) {
        // Never lost: with nobody to hand it to, it goes to standard error.
        if (note)
            *note = said.text();
        else
            std::println(stderr, "{}", said.text().toStdString());
    });
    call.ask(request);
    loop.exec();
    return ok;
}

AiRequest BookOps::bookQuestion(const Document &document, const QString &question, int lastSection, bool *trimmed, const QString &known,
                                const QString &marks) {
    const int last = lastSection < 0 ? document.count() - 1 : qBound(0, lastSection, document.count() - 1);
    QString words;
    for (int section = 0; section <= last; ++section)
        words += document.text(section) + "\n\n";
    const Prompts::Excerpt excerpt = Prompts::fit(words);
    if (trimmed)
        *trimmed = excerpt.trimmed;
    AiRequest request;
    request.system = Prompts::companion(document.meta());
    request.messages.append({"user", Prompts::question(excerpt.text, {}, question, known, marks)});
    request.prose = true;
    return request;
}

QString BookOps::readersMarks(const Library *library, qint64 bookId, int lastSection) {
    if (!library || bookId <= 0 || !library->book(bookId))
        return {};
    return AnnotationContext::forQuestion(*library, bookId, AnnotationContext::cutFor(*library, bookId, lastSection), Settings());
}

QList<Curation::BookNotes> BookOps::booksWithNotes(const Library &library) { return booksWithNotes(library, library.books()); }

QList<Curation::BookNotes> BookOps::booksWithNotes(const Library &library, const QList<Book> &books) {
    QList<Curation::BookNotes> noted;
    for (const Book &book : books)
        noted.append({book, library.notes(book.id, "recap").text});
    return noted;
}

BookOps::LookUp BookOps::lookUp(const Library &library, const Book &book, bool ai) {
    LookUp result;
    Settings settings;
    const Plugins plugins(&settings);
    QNetworkAccessManager network;
    // Asks a set of sources and waits for them all.
    auto askAll = [&](const QList<MetadataSource *> &sources) {
        if (sources.isEmpty())
            return;
        int waiting = sources.size();
        // In the order the sources are listed, not the order they answer in,
        // so the same look-up numbers its candidates the same way each time.
        QList<QList<MetaCandidate>> answers(sources.size());
        QEventLoop loop;
        for (qsizetype at = 0; at < sources.size(); ++at) {
            MetadataSource *source = sources.at(at);
            QObject::connect(source, &MetadataSource::found, &loop, [&answers, &waiting, &loop, at](const QList<MetaCandidate> &found) {
                answers[at] = found;
                if (--waiting == 0)
                    loop.quit();
            });
            QObject::connect(source, &MetadataSource::failed, &loop, [&result, &waiting, &loop](const Failure &problem) {
                result.problems << problem.text();
                if (--waiting == 0)
                    loop.quit();
            });
            source->search(book.meta);
        }
        loop.exec();
        QList<MetaCandidate> found;
        for (const QList<MetaCandidate> &answer : std::as_const(answers))
            found += answer;
        // The AI's judgement is the recommendation, so it leads.
        result.candidates = qobject_cast<AiMetadataSource *>(sources.first()) ? found + result.candidates : result.candidates + found;
    };
    // The sources script plugins add are asked with the others.
    CommandScripts scripts(&settings, library.root());
    askAll(plugins.sources(plugins.list(), &network, &network) + scripts.plugins().metadataSources(&network));
    if (!ai)
        return result;

    const std::unique_ptr<AiProvider> provider = AiRegistry::answerer(settings)(&result.error);
    if (!provider)
        return result;
    QString opening;
    for (const QString &format : book.formats) {
        if (!Formats::readable(format))
            continue;
        if (const auto document = Formats::open(library.formatPath(book.id, format)))
            for (int section = 0; section < document->count() && opening.size() < 6000; ++section)
                opening += document->text(section) + "\n\n";
        break;
    }
    // Owned by the network manager, like the other sources.
    auto *judge = new AiMetadataSource(provider.get(), QFileInfo(library.formatPath(book.id)).fileName(), opening.left(6000),
                                       &network);
    judge->setFound(result.candidates);
    askAll({judge});
    return result;
}

QJsonObject BookOps::candidateJson(const Book &book, const MetaCandidate &candidate) {
    const MetaDiff diff = whatItBrings(book.meta, book.hasCover, candidate);
    QJsonArray changes;
    for (const MetaDiff::Change &change : diff.changes)
        changes << QJsonObject{{"field", change.field}, {"from", change.from}, {"to", change.to}};
    QJsonObject object = candidate.toJson();
    object.insert("adds", QJsonArray::fromStringList(diff.adds));
    object.insert("changes", changes);
    return object;
}

QString BookOps::candidateId(const MetaCandidate &candidate) {
    // What it would give the book; the AI's "why" is how it was chosen.
    QJsonObject details = candidate.toJson();
    details.remove("why");
    const QByteArray hash = QCryptographicHash::hash(QJsonDocument(details).toJson(QJsonDocument::Compact), QCryptographicHash::Sha1);
    QString name;
    for (const QChar c : candidate.source.normalized(QString::NormalizationForm_KD).toLower())
        if (c.isLetterOrNumber() && c.unicode() < 128)
            name += c;
        else if (!name.isEmpty() && !name.endsWith('-'))
            name += '-';
    while (name.endsWith('-'))
        name.chop(1);
    return (name.isEmpty() ? QString("candidate") : name.left(24)) + "-" + QString::fromLatin1(hash.toHex().left(8));
}

namespace {

// Where the last listing of a book's candidates is kept, per library.
QString listingFile(const Library &library, qint64 bookId) {
    const QByteArray which = QCryptographicHash::hash(library.root().toUtf8(), QCryptographicHash::Sha1).toHex().left(12);
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
           + QString("/omabook/lookups/%1-%2.json").arg(QString::fromLatin1(which)).arg(bookId);
}

} // namespace

void BookOps::rememberListing(const Library &library, qint64 bookId, bool ai, const QList<MetaCandidate> &candidates) {
    QJsonArray list;
    for (const MetaCandidate &candidate : candidates) {
        QJsonObject object = candidate.toJson();
        object.insert("candidate_id", candidateId(candidate));
        list << object;
    }
    const QString file = listingFile(library, bookId);
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile out(file);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(QJsonObject{{"book", bookId}, {"ai", ai}, {"at", QDateTime::currentSecsSinceEpoch()},
                                            {"candidates", list}})
                      .toJson(QJsonDocument::Compact));
        out.commit();
    }
}

std::optional<BookOps::Listing> BookOps::lastListing(const Library &library, qint64 bookId) {
    QFile in(listingFile(library, bookId));
    if (!in.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QJsonObject object = QJsonDocument::fromJson(in.readAll()).object();
    const qint64 age = QDateTime::currentSecsSinceEpoch() - object.value("at").toInteger();
    if (object.value("book").toInteger() != bookId || age < 0 || age > listingLife)
        return std::nullopt;
    Listing listing;
    listing.ai = object.value("ai").toBool();
    for (const QJsonValue &value : object.value("candidates").toArray()) {
        listing.candidates << MetaCandidate::fromJson(value.toObject(), value["source"].toString());
        listing.ids << value["candidate_id"].toString();
    }
    return listing;
}

void BookOps::forgetListing(const Library &library, qint64 bookId) { QFile::remove(listingFile(library, bookId)); }

bool BookOps::applyCandidate(Library &library, qint64 id, const MetaCandidate &candidate, QString *error) {
    const auto book = library.book(id);
    if (!book) {
        *error = QString("There is no book %1 in the library.").arg(id);
        return false;
    }
    BookMeta meta = book->meta;
    meta.apply(candidate.meta);
    if (candidate.coverUrl.isValid()) {
        QNetworkAccessManager network;
        QEventLoop wait;
        fetchCover(&network, candidate.coverUrl, &wait, [&](const QImage &cover) {
            if (cover.width() > 50)
                meta.cover = cover;
            wait.quit();
        });
        wait.exec();
    }
    return library.setMeta(id, meta, error);
}

std::expected<void, QString> BookOps::setIdentifiers(Library &library, qint64 id, const QList<QPair<QString, QString>> &identifiers,
                                                     std::optional<qint64> at) {
    if (!library.book(id))
        return std::unexpected(QString("There is no book %1 in the library.").arg(id));
    static const QRegularExpression unfit("[\\s=]");
    for (const auto &[scheme, value] : identifiers) {
        if (scheme.trimmed().isEmpty() || unfit.match(scheme.trimmed()).hasMatch())
            return std::unexpected(
                QString("\"%1\" is not a scheme: name one such as goodreads, isbn or calibre, without spaces.").arg(scheme));
        if (scheme.trimmed().compare("generated", Qt::CaseInsensitive) == 0)
            return std::unexpected("\"generated\" says which plugin made a book, and only that plugin sets it, when it makes the book.");
    }
    for (const auto &[scheme, value] : identifiers)
        if (!library.setIdentifier(id, scheme.trimmed(), value.trimmed(), at))
            return std::unexpected("The library can't be written.");
    return {};
}

QString BookOps::convert(Library &library, qint64 id, const QString &to, const QString &from, QString *error) {
    const QString source = library.formatPath(id, from);
    if (source.isEmpty()) {
        *error = "There is no such book or format in the library.";
        return {};
    }
    const QString format = to.isEmpty() ? QString("epub") : to.toLower();
    if (Formats::extension(source) == format) {
        *error = "The book already is " + Formats::name(format) + ".";
        return {};
    }
    const QTemporaryDir scratch;
    const QString output = scratch.filePath("converted." + format);
    // Calibre's converter, unless the Calibre plugin is switched off.
    Settings settings;
    const CalibrePlugin calibre(&settings);
    Converter converter(calibre.converter());
    converter.setProgram(calibre.converter(), calibre.converterProblem());
    QEventLoop loop;
    QObject::connect(&converter, &Converter::finished, &loop, [error, &loop](const QString &, const QString &problem) {
        *error = problem;
        loop.quit();
    });
    QMetaObject::invokeMethod(&converter, [&converter, &source, &output] { converter.convert(source, output); }, Qt::QueuedConnection);
    loop.exec();
    if (!error->isEmpty())
        return {};
    // A file of that format the book has already is kept, in the trash.
    if (const auto added = library.addFormat(id, output, Library::SameFormat::Trash); !added) {
        *error = added.error().text();
        return {};
    }
    return library.formatPath(id, format);
}

QList<Proposal> BookOps::tidy(const QList<Book> &books, const QList<Proposal> &series) {
    QList<Proposal> proposals = Curation::duplicates(books) + Curation::authorSpellings(books) + series;
    // Merges last: they take books away that other proposals may name.
    std::ranges::stable_sort(proposals,
                     [](const Proposal &a, const Proposal &b) { return a.kind != "duplicate" && b.kind == "duplicate"; });
    return proposals;
}

QJsonObject BookOps::proposalJson(const Book &book, const Proposal &proposal) {
    QJsonObject object{{"kind", proposal.kind}, {"id", proposal.bookId}, {"title", book.meta.title}};
    if (proposal.kind == "duplicate") {
        object.insert("folds_in", proposal.otherId);
        // Low: the titles only agree once a subtitle is left off, or something would be lost ("drops").
        object.insert("confidence", proposal.waits() ? "low" : "high");
        if (!proposal.dropped.isEmpty())
            object.insert("drops", QJsonArray::fromStringList(proposal.dropped));
    } else if (proposal.kind == "author") {
        object.insert("authors", QJsonArray::fromStringList(proposal.meta.authors));
    } else {
        object.insert("series", proposal.meta.series);
        object.insert("series_index", proposal.meta.seriesIndex);
    }
    if (const QString why = Curation::doubt(proposal); !why.isEmpty())
        object.insert("why", why);
    return object;
}

Proposal BookOps::proposalFromJson(const QJsonObject &object) {
    Proposal proposal;
    proposal.kind = object.value("kind").toString();
    proposal.bookId = object.value("id").toInteger();
    proposal.otherId = object.value("folds_in").toInteger();
    for (const QJsonValue &author : object.value("authors").toArray())
        proposal.meta.authors << author.toString();
    proposal.meta.series = object.value("series").toString();
    proposal.meta.seriesIndex = object.value("series_index").toDouble();
    return proposal;
}

std::expected<void, Failure> BookOps::writeDetailsWhenAsked(Library &library, qint64 id, bool asked) {
    const std::optional<Book> book = asked ? library.book(id) : std::nullopt;
    if (!book || !book->formats.contains(QStringLiteral("epub")))
        return {};
    return library.writeDetails(id).transform([](const Library::DetailsWritten &) {});
}

// The yes or no of a book, as `omabook set --paper`, the tools' "paper" and
// the window's tick say it. Yes of a book with no copy makes one. No removes
// the copies it has, one by one, when none of them carries anything of its
// own or is lent out; where one does or is, nothing is removed and the answer
// is why (CopiesHaveDetails, CopyLentOut): what was said of a copy is not
// lost to a tick, nor a copy someone has.
std::expected<void, Failure> BookOps::setPaper(Library &library, qint64 book, bool paper, std::optional<qint64> at) {
    const Library::Batch batch(library);
    if (paper) {
        if (!library.setPaper(book, true, at))
            return std::unexpected(Failure(Failure::Code::LibraryUnwritable, {QString()}));
        return {};
    }
    if (const auto may = mayLosePaper(library, book); !may)
        return may;
    for (const PaperCopy &copy : PaperCopies::of(library, book))
        if (const auto removed = CopyOps::remove(library, copy.id, Loans::Lent::Refuse, at); !removed)
            return std::unexpected(removed.error());
    return {};
}

std::expected<void, Failure> BookOps::mayLosePaper(const Library &library, qint64 book) {
    const QList<PaperCopy> copies = PaperCopies::of(library, book);
    if (std::ranges::any_of(copies, [](const PaperCopy &copy) { return !copy.details.isEmpty(); }))
        return std::unexpected(Failure(Failure::Code::CopiesHaveDetails, {QString::number(book)}));
    // Nor a copy that is lent out: it goes only by itself, when told to (#374).
    for (const PaperCopy &copy : copies)
        if (const auto may = Loans::mayRemoveCopy(library, copy.id); !may)
            return may;
    return {};
}

std::expected<void, Failure> BookOps::paperAsTold(Library &library, qint64 book, const QJsonValue &told) {
    return told.isBool() ? setPaper(library, book, told.toBool()) : std::expected<void, Failure>{};
}
