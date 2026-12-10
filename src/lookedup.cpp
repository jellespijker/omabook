#include "lookedup.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QUrl>
#include <algorithm>
#include <array>

#include "untrustedtext.h"

using namespace Qt::StringLiterals;

namespace {

constexpr std::array states{"looked"_L1, "none"_L1, "asked"_L1, "found"_L1, "refused"_L1, "chosen"_L1};
constexpr std::array kinds{"name"_L1, "same"_L1, "date"_L1, "order"_L1};
constexpr std::array orders{"before"_L1, "after"_L1};

// Words of others: plain, on one line, and no more than there is room for.
[[nodiscard]] QString words(const QJsonValue &value, qsizetype most) {
    return UntrustedText::plain(value.toString()).simplified().left(most);
}

} // namespace

QJsonObject LookedUp::Claim::toJson() const {
    QJsonObject object{{"kind", kinds.at(static_cast<std::size_t>(kind)).toString()},
                       {"cite", QJsonObject{{"work", work}, {"chapter", chapter}}}};
    if (!name.isEmpty())
        object.insert("name", name);
    if (kind == Kind::Date && time)
        object.insert("when", time->toJson());
    if (kind == Kind::Order)
        object.insert("order", orders.at(static_cast<std::size_t>(order)).toString());
    return object;
}

QString LookedUp::Claim::relation() const {
    if (kind == Kind::Same)
        return u"same as"_s;
    if (kind == Kind::Order)
        return order == Order::Before ? u"before"_s : u"after"_s;
    return {};
}

std::optional<LookedUp::Claim> LookedUp::Claim::parse(const QJsonObject &object) {
    const auto *const kind = std::ranges::find(kinds, object.value("kind"_L1).toString());
    const QJsonObject cite = object.value("cite"_L1).toObject();
    Claim claim{.kind = Kind::Name,
                .name = words(object.value("name"_L1), mostName),
                .time = std::nullopt,
                .order = object.value("order"_L1).toString() == "after"_L1 ? Order::After : Order::Before,
                .work = words(cite.value("work"_L1), mostCited),
                .chapter = words(cite.value("chapter"_L1), mostCited)};
    if (kind == kinds.end() || claim.work.isEmpty() || claim.chapter.isEmpty())
        return std::nullopt;
    claim.kind = static_cast<Kind>(kind - kinds.begin());
    if (claim.kind == Kind::Date) {
        const auto time = EventTime::parse(object.value("when"_L1).toObject());
        if (!time || !time->on.any())
            return std::nullopt;
        claim.time = *time;
        claim.time->said.clear();
        claim.name.clear();
        return claim;
    }
    if (claim.kind == Kind::Order && !std::ranges::contains(orders, object.value("order"_L1).toString()))
        return std::nullopt;
    return claim.name.isEmpty() ? std::nullopt : std::optional(claim);
}

bool LookedUp::Page::isId(const QString &id) { return !id.isEmpty() && id.size() <= mostId && id == UntrustedText::plain(id).simplified(); }

QJsonObject LookedUp::Page::toJson() const { return {{"id", id}, {"title", title}}; }

std::optional<LookedUp::Page> LookedUp::Page::parse(const QJsonObject &object) {
    Page page{.id = object.value("id"_L1).toString(), .title = words(object.value("title"_L1), mostName)};
    if (!isId(page.id) || page.title.isEmpty())
        return std::nullopt;
    return page;
}

QJsonObject LookedUp::Fact::toJson() const {
    QJsonObject object{{"work", work}, {"name", name}, {"state", states.at(static_cast<std::size_t>(state)).toString()}};
    if (page)
        object.insert("page", page->toJson());
    if (!link.isEmpty())
        object.insert("link", link);
    if (claim)
        object.insert("claim", claim->toJson());
    QJsonArray list;
    for (const Page &candidate : candidates)
        list << candidate.toJson();
    if (!list.isEmpty())
        object.insert("candidates", list);
    if (byPerson)
        object.insert("by", u"person"_s);
    return object;
}

QString LookedUp::Fact::written() const { return QString::fromUtf8(QJsonDocument(toJson()).toJson(QJsonDocument::Compact)); }

std::optional<LookedUp::Fact> LookedUp::Fact::parse(const QString &value) {
    const QJsonObject object = QJsonDocument::fromJson(value.toUtf8()).object();
    const auto *const state = std::ranges::find(states, object.value("state"_L1).toString());
    Fact fact{.work = words(object.value("work"_L1), mostName),
              .name = words(object.value("name"_L1), mostName),
              .state = State::Looked,
              .page = Page::parse(object.value("page"_L1).toObject()),
              .link = object.value("link"_L1).toString(),
              .claim = Claim::parse(object.value("claim"_L1).toObject()),
              .candidates = {},
              .byPerson = object.value("by"_L1).toString() == "person"_L1};
    if (state == states.end() || fact.work.isEmpty() || fact.name.isEmpty())
        return std::nullopt;
    // It came from another computer, perhaps: a link to a page on the web, or none.
    if (const QUrl link(fact.link); !link.isValid() || !QStringList{u"https"_s, u"http"_s}.contains(link.scheme()))
        fact.link.clear();
    fact.state = static_cast<State>(state - states.begin());
    // A claim is kept with the page it came from, or not at all.
    if (fact.state == State::Found && (!fact.page || !fact.claim))
        return std::nullopt;
    const QJsonArray list = object.value("candidates"_L1).toArray();
    for (qsizetype index = 0; index < list.size() && fact.candidates.size() < mostCandidates; ++index)
        if (const auto candidate = Page::parse(list.at(index).toObject()))
            fact.candidates << *candidate;
    return fact;
}

bool LookedUp::isKind(QStringView kind) { return kind == History::factKind() || kind == factKind(); }

std::optional<QString> LookedUp::kept(QStringView kind, const QString &value) {
    if (kind == History::factKind())
        return History::Note::kept(value);
    if (kind != factKind())
        return std::nullopt;
    const auto fact = Fact::parse(value);
    return fact ? fact->written() : QString();
}
