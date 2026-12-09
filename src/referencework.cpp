#include "referencework.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QUrl>
#include <algorithm>

#include "untrustedtext.h"
#include "wikidata.h"

using namespace Qt::StringLiterals;

namespace {

// The most a list in plugin.json's "covers" holds, and a name in it.
constexpr qsizetype mostCovered = 50;

[[nodiscard]] QStringList names(const QJsonValue &value) {
    QStringList list;
    for (const auto &item : value.toArray())
        if (const QString name = item.toString().simplified(); !name.isEmpty() && list.size() < mostCovered)
            list << name;
    return list;
}

// A path of the host's with one place for what is sent, and nothing else to fill in.
[[nodiscard]] bool pathWith(const QString &path, QStringView place) {
    return path.startsWith(u'/') && path.count(place) == 1 && path.count(u'{') == 1 && path.count(u'}') == 1 && !path.contains(u"//"_s)
           && !path.contains(u'#');
}

[[nodiscard]] bool among(const QStringList &names, const QString &name) {
    const QString wanted = Reference::compared(name);
    return !wanted.isEmpty() && std::ranges::any_of(names, [&wanted](const QString &one) { return Reference::compared(one) == wanted; });
}

} // namespace

QString Reference::compared(const QString &name) { return Wikidata::Source::compared(name); }

bool Reference::Covers::book(const BookMeta &meta) const {
    return std::ranges::any_of(meta.authors, [this](const QString &author) { return among(authors, author); }) || among(series, meta.series)
           || among(worlds, meta.series) || std::ranges::any_of(meta.tags, [this](const QString &tag) { return among(worlds, tag); });
}

std::expected<Reference::Declaration, Reference::Declaration::Wrong> Reference::Declaration::parse(const QString &id,
                                                                                                   const QJsonValue &value) {
    static const QRegularExpression hostName(u"^[a-z0-9]([a-z0-9-]*[a-z0-9])?(\\.[a-z0-9]([a-z0-9-]*[a-z0-9])?)+$"_s);
    const QJsonObject object = value.toObject();
    const QJsonObject covers = object.value("covers"_L1).toObject();
    Declaration declaration{.id = id,
                            .title = object.value("title"_L1).toString().simplified(),
                            .host = object.value("host"_L1).toString().toLower(),
                            .search = object.value("search"_L1).toString(),
                            .page = object.value("page"_L1).toString(),
                            .link = object.value("link"_L1).toString(),
                            .covers = {.authors = names(covers.value("authors"_L1)),
                                       .series = names(covers.value("series"_L1)),
                                       .worlds = names(covers.value("worlds"_L1))}};
    if (!value.isObject() || declaration.title.isEmpty())
        return std::unexpected(Wrong::Shape);
    if (!hostName.match(declaration.host).hasMatch())
        return std::unexpected(Wrong::Host);
    if (!pathWith(declaration.search, u"{name}") || !pathWith(declaration.page, u"{id}") || !pathWith(declaration.link, u"{id}"))
        return std::unexpected(Wrong::Paths);
    if (declaration.covers.authors.isEmpty() && declaration.covers.series.isEmpty() && declaration.covers.worlds.isEmpty())
        return std::unexpected(Wrong::Covers);
    return declaration;
}

QString Reference::Declaration::linkTo(const QString &page) const {
    QString path = link;
    path.replace(u"{id}"_s, QString::fromLatin1(QUrl::toPercentEncoding(page)));
    return u"https://"_s + host + path;
}

std::optional<Reference::Candidate> Reference::checked(const QString &id, const QJsonValue &said) {
    const QJsonObject object = said.toObject();
    const QJsonArray aliases = object.value("aliases"_L1).toArray();
    const QJsonArray claims = object.value("claims"_L1).toArray();
    const QString title = object.value("title"_L1).toString();
    if (!said.isObject() || title.size() > LookedUp::mostName * 4 || aliases.size() > mostAliases || claims.size() > mostClaims)
        return std::nullopt;
    const auto page = LookedUp::Page::parse({{"id", id}, {"title", title}});
    if (!page)
        return std::nullopt;
    Candidate candidate{.page = *page, .aliases = {}, .claims = {}};
    for (const auto &alias : aliases)
        if (const auto name = UntrustedText::plain(alias.toString()).simplified().left(LookedUp::mostName); !name.isEmpty())
            candidate.aliases << name;
    for (const auto &claim : claims)
        if (const auto read = LookedUp::Claim::parse(claim.toObject()))
            candidate.claims << *read;
    return candidate;
}

std::optional<QStringList> Reference::pagesIn(const QJsonValue &said, const QByteArray &answer) {
    const QJsonArray list = said.toArray();
    if (!said.isArray() || list.size() > mostPages)
        return std::nullopt;
    const QString text = QString::fromUtf8(answer);
    QStringList ids;
    for (const auto &item : list) {
        const QString id = item.toString();
        // Only an id the work itself answered: a plugin can't send anything else.
        if (!LookedUp::Page::isId(id) || !text.contains(id))
            return std::nullopt;
        if (!ids.contains(id))
            ids << id;
    }
    return ids;
}
