#include "wikidata.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <ranges>

#include "searchfold.h"

using namespace Qt::StringLiterals;

namespace {

// The most read of one answer, and waited for it.
constexpr qint64 mostBytes = qint64{8} * 1024 * 1024;
constexpr int patience = 15000;
// The most asked for by name, and read of those.
constexpr int mostSearched = 20;
constexpr qsizetype mostRead = 10;
// Wikidata's precisions: 9 a year, 10 a month, 11 a day.
constexpr int yearPrecision = 9, monthPrecision = 10, dayPrecision = 11;

[[nodiscard]] Failure unreachable(const QString &why) { return {Failure::Code::CatalogUnreachable, {u"Wikidata"_s, why}}; }
// An answer that isn't what was asked for, or too long to be.
[[nodiscard]] Failure strange() { return {Failure::Code::CatalogAnswerStrange, {u"Wikidata"_s}}; }

[[nodiscard]] std::expected<QJsonObject, Failure> object(const QByteArray &answer) {
    const QJsonDocument document = QJsonDocument::fromJson(answer);
    if (!document.isObject() || document.object().contains("error"_L1))
        return std::unexpected(strange());
    return document.object();
}

struct Value {
    EventTime::Point point;
    bool julian = false;
};

// One time of a statement; nothing for one coarser than a year, of another
// calendar, or not a time.
[[nodiscard]] std::optional<Value> timeValue(const QJsonObject &value) {
    static const QRegularExpression form(u"^([+-])(\\d{1,16})-(\\d{2})-(\\d{2})T"_s);
    const auto match = form.match(value.value("time"_L1).toString());
    const int precision = value.value("precision"_L1).toInt();
    const QString model = value.value("calendarmodel"_L1).toString();
    const bool julian = model.endsWith("/Q1985786"_L1);
    if (!match.hasMatch() || precision < yearPrecision || (!julian && !model.endsWith("/Q1985727"_L1)))
        return std::nullopt;
    const qint64 written = match.captured(2).toLongLong();
    if (written == 0 || written > 999999)
        return std::nullopt;
    // Wikidata writes 1 BC as -1; the chronology counts it as year 0.
    Value read{.point = {.year = match.captured(1) == "-"_L1 ? 1 - written : written, .month = {}, .day = {}, .hour = {}, .minute = {}},
               .julian = julian};
    const int month = match.captured(3).toInt();
    const int day = match.captured(4).toInt();
    if (precision >= monthPrecision && month >= 1 && month <= 12)
        read.point.month = month;
    if (precision >= dayPrecision && read.point.month && day >= 1)
        read.point.day = day;
    // A day only the Julian calendar has (29 February 1500) is left to its month.
    if (!EventTime::Point::parse(read.point.text(), true))
        read.point.day.reset();
    return read;
}

// The times a property gives: those of the preferred rank when there are any,
// else of the normal one.
[[nodiscard]] QList<Value> valuesOf(const QJsonObject &claims, const QString &property) {
    QList<Value> normal;
    QList<Value> preferred;
    for (const auto &entry : claims.value(property).toArray()) {
        const QJsonObject claim = entry.toObject();
        const QJsonObject snak = claim.value("mainsnak"_L1).toObject();
        const QString rank = claim.value("rank"_L1).toString();
        if (rank == "deprecated"_L1 || snak.value("snaktype"_L1).toString() != "value"_L1)
            continue;
        if (const auto value = timeValue(snak.value("datavalue"_L1).toObject().value("value"_L1).toObject()))
            (rank == "preferred"_L1 ? preferred : normal) << *value;
    }
    return preferred.isEmpty() ? normal : preferred;
}

[[nodiscard]] bool before(const Value &one, const Value &other) { return !other.point.notAfter(one.point); }

// The earliest or the latest of some values.
[[nodiscard]] std::optional<Value> outermost(const QList<Value> &values, bool latest) {
    if (values.isEmpty())
        return std::nullopt;
    return latest ? *std::ranges::max_element(values, before) : *std::ranges::min_element(values, before);
}

// When an entity happened: its point in time, else its start and end. Where
// the source gives several that differ, it is a span from the first to the
// last, and no more than roughly.
[[nodiscard]] std::optional<std::pair<EventTime, bool>> whenOf(const QJsonObject &claims) {
    const QList<Value> points = valuesOf(claims, u"P585"_s);
    const auto from = outermost(points.isEmpty() ? valuesOf(claims, u"P580"_s) : points, false);
    const auto to = outermost(points.isEmpty() ? valuesOf(claims, u"P582"_s) : points, true);
    if (!from && !to)
        return std::nullopt;
    EventTime time;
    time.on.calendar = EventTime::gregorianName();
    const bool moment = from && to && from->point.text() == to->point.text();
    if (moment) {
        time.on.at = from->point;
    } else {
        if (from)
            time.on.from = from->point;
        if (to)
            time.on.to = to->point;
        time.approximate = !points.isEmpty();
    }
    // What the chronology refuses (a span that ends before it begins) is no date.
    if (!EventTime::parse(time.toJson()))
        return std::nullopt;
    return std::pair{time, (from ? from->julian : to->julian)};
}

[[nodiscard]] QString inLanguage(const QJsonObject &texts, const QString &language) {
    const QString own = texts.value(language).toObject().value("value"_L1).toString();
    return own.isEmpty() ? texts.value("en"_L1).toObject().value("value"_L1).toString() : own;
}

} // namespace

Wikidata::Source::Source() : m_api(u"https://www.wikidata.org/w/api.php"_s) {
    const QUrl stand(qEnvironmentVariable("OMABOOK_WIKIDATA_API"));
    if (stand.isValid() && (stand.host() == "127.0.0.1"_L1 || stand.host() == "localhost"_L1))
        m_api = stand;
}

QString Wikidata::Source::compared(const QString &name) {
    static const QRegularExpression article(u"^(?:(?:the|an|a|de|het|een|der|die|das|le|la|les|el|los|las)\\s+|l['’])"_s);
    return SearchFold::folded(name.simplified()).remove(article);
}

std::expected<Wikidata::Source::Matches, Failure> Wikidata::Source::matching(const QByteArray &answer, const QString &name) {
    const auto read = object(answer);
    if (!read || !read->value("search"_L1).isArray())
        return std::unexpected(strange());
    const QString wanted = compared(name);
    const QJsonArray results = read->value("search"_L1).toArray();
    Matches matches;
    bool last = false;
    for (qsizetype index = 0; index < results.size() && index < mostSearched; ++index) {
        const QJsonObject result = results.at(index).toObject();
        const QJsonObject match = result.value("match"_L1).toObject();
        const QString kind = match.value("type"_L1).toString();
        const QString id = result.value("id"_L1).toString();
        last = (kind == "label"_L1 || kind == "alias"_L1) && compared(match.value("text"_L1).toString()) == wanted;
        if (last && History::Item::isId(id))
            matches.ids << id;
    }
    // More to come, and the last one read still went by the name.
    matches.more = read->contains("search-continue"_L1) && last;
    return matches;
}

std::expected<QList<History::Item>, Failure> Wikidata::Source::dated(const QByteArray &answer, const QStringList &ids,
                                                                     const QString &language) {
    const auto read = object(answer);
    if (!read || !read->value("entities"_L1).isObject())
        return std::unexpected(strange());
    const QJsonObject entities = read->value("entities"_L1).toObject();
    QList<History::Item> items;
    for (const QString &id : ids) {
        const QJsonObject entity = entities.value(id).toObject();
        const auto when = whenOf(entity.value("claims"_L1).toObject());
        if (!when)
            continue;
        const QJsonObject json{{"id", id},
                               {"label", inLanguage(entity.value("labels"_L1).toObject(), language)},
                               {"description", inLanguage(entity.value("descriptions"_L1).toObject(), language)},
                               {"calendar", when->second ? u"julian"_s : u"gregorian"_s},
                               {"when", when->first.toJson()}};
        if (const auto item = History::Item::parse(json))
            items << *item;
    }
    return items;
}

std::expected<QByteArray, Failure> Wikidata::Source::get(const QList<std::pair<QString, QString>> &query) {
    QStringList parts{u"format=json"_s};
    for (const auto &[key, value] : query)
        parts << key + u'=' + QString::fromLatin1(QUrl::toPercentEncoding(value));
    QUrl url = m_api;
    url.setQuery(parts.join(u'&'), QUrl::StrictMode);
    QNetworkRequest request(url);
    // Wikimedia asks clients to say who they are and where to read about them:
    // the app, its version and the project's page, and nothing of the person.
    request.setHeader(QNetworkRequest::UserAgentHeader, "Omabook/" OMABOOK_VERSION " (https://github.com/jellespijker/omabook)");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(patience);
    const std::unique_ptr<QNetworkReply> reply(m_network.get(request));
    bool tooLong = false;
    QEventLoop loop;
    QObject::connect(reply.get(), &QNetworkReply::downloadProgress, &loop, [&](qint64 received) {
        if (received > mostBytes) {
            tooLong = true;
            reply->abort();
        }
    });
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished())
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 429)
        return std::unexpected(Failure(Failure::Code::CatalogTurnsAway, {u"Wikidata"_s}));
    if (tooLong)
        return std::unexpected(strange());
    if (reply->error() != QNetworkReply::NoError || status != 200)
        return std::unexpected(unreachable(reply->error() != QNetworkReply::NoError ? reply->errorString() : QString::number(status)));
    return reply->read(mostBytes);
}

std::expected<Wikidata::Found, Failure> Wikidata::Source::find(const QString &name, const QStringList &languages) {
    // Searched without a leading article, which the source's names don't carry.
    static const QRegularExpression article(u"^(?:(?:the|an|a|de|het|een|der|die|das|le|la|les|el|los|las)\\s+|l['’])"_s,
                                            QRegularExpression::CaseInsensitiveOption);
    const QString term = name.simplified().left(History::mostName).remove(article);
    Found found;
    if (term.isEmpty() || languages.isEmpty())
        return found;
    QStringList ids;
    for (const QString &language : languages) {
        const auto answer = get({{u"action"_s, u"wbsearchentities"_s},
                                 {u"type"_s, u"item"_s},
                                 {u"limit"_s, QString::number(mostSearched)},
                                 {u"language"_s, language},
                                 {u"search"_s, term}});
        if (!answer)
            return std::unexpected(answer.error());
        const auto matches = matching(*answer, name);
        if (!matches)
            return std::unexpected(matches.error());
        found.more = found.more || matches->more;
        for (const QString &id : matches->ids)
            if (!ids.contains(id))
                ids << id;
    }
    if (ids.isEmpty())
        return found;
    found.more = found.more || ids.size() > mostRead;
    ids = ids.mid(0, mostRead);
    const auto answer = get({{u"action"_s, u"wbgetentities"_s},
                             {u"props"_s, u"labels|descriptions|claims"_s},
                             {u"languages"_s, (languages + QStringList{u"en"_s}).join(u'|')},
                             {u"ids"_s, ids.join(u'|')}});
    if (!answer)
        return std::unexpected(answer.error());
    const auto items = dated(*answer, ids, languages.first());
    if (!items)
        return std::unexpected(items.error());
    found.events = *items;
    found.more = found.more || found.events.size() > History::mostCandidates;
    found.events = found.events.mid(0, History::mostCandidates);
    return found;
}
