#include "historynote.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <algorithm>
#include <array>
#include <tuple>

#include "untrustedtext.h"

using namespace Qt::StringLiterals;

namespace {

constexpr std::array states{"named"_L1, "none"_L1, "asked"_L1, "found"_L1, "picked"_L1, "refused"_L1};

// Words of others: plain, on one line, and no more than there is room for.
[[nodiscard]] QString words(const QJsonValue &value, qsizetype most) {
    return UntrustedText::plain(value.toString()).simplified().left(most);
}

} // namespace

bool History::Item::isId(const QString &id) {
    static const QRegularExpression form(u"^Q[1-9][0-9]{0,11}$"_s);
    return form.match(id).hasMatch();
}

QString History::Item::url() const { return link.isEmpty() ? u"https://www.wikidata.org/wiki/"_s + id : link; }

QJsonObject History::Item::toJson() const {
    return {{"id", id},
            {"label", label},
            {"description", description},
            {"calendar", julian ? u"julian"_s : u"gregorian"_s},
            {"when", time.toJson()}};
}

std::optional<History::Item> History::Item::parse(const QJsonObject &object) {
    const auto time = EventTime::parse(object.value("when"_L1).toObject());
    Item item{.id = object.value("id"_L1).toString(),
              .label = words(object.value("label"_L1), mostName),
              .description = words(object.value("description"_L1), mostDescription),
              .julian = object.value("calendar"_L1).toString() == "julian"_L1,
              .time = {},
              .link = {}};
    if (!isId(item.id) || !time || !time->on.any() || !time->on.gregorian() || !time->also.isEmpty())
        return std::nullopt;
    item.time = *time;
    item.time.said.clear();
    return item;
}

QString History::Note::stateName(State state) { return states.at(static_cast<std::size_t>(state)).toString(); }

QJsonObject History::Note::toJson() const {
    QJsonObject object{{"state", stateName(state)}, {"name", name}};
    if (item)
        object.insert("item", item->toJson());
    QJsonArray list;
    for (const Item &candidate : candidates)
        list << candidate.toJson();
    if (!list.isEmpty())
        object.insert("candidates", list);
    if (saidAt > 0)
        object.insert("said_at", saidAt);
    if (byPerson)
        object.insert("by", u"person"_s);
    if (placed)
        object.insert("placed", true);
    return object;
}

QString History::Note::written() const { return QString::fromUtf8(QJsonDocument(toJson()).toJson(QJsonDocument::Compact)); }

std::optional<History::Note> History::Note::parse(const QString &value) {
    const QJsonObject object = QJsonDocument::fromJson(value.toUtf8()).object();
    const auto *const state = std::ranges::find(states, object.value("state"_L1).toString());
    Note note;
    note.name = words(object.value("name"_L1), mostName);
    if (state == states.end() || note.name.isEmpty())
        return std::nullopt;
    note.state = static_cast<State>(state - states.begin());
    note.item = Item::parse(object.value("item"_L1).toObject());
    const QJsonArray list = object.value("candidates"_L1).toArray();
    for (qsizetype index = 0; index < list.size() && note.candidates.size() < mostCandidates; ++index)
        if (const auto candidate = Item::parse(list.at(index).toObject()))
            note.candidates << *candidate;
    note.saidAt = std::max<qint64>(0, object.value("said_at"_L1).toInteger());
    note.byPerson = object.value("by"_L1).toString() == "person"_L1;
    note.placed = object.value("placed"_L1).toBool();
    return note;
}

QString History::Note::kept(const QString &value) {
    const auto note = parse(value);
    return note ? note->written() : QString();
}

bool History::Note::outranks(const Note &other) const {
    const auto rank = [](const Note &note) {
        const int found = note.state == State::Named ? 0 : 1;
        return std::tuple{note.byPerson ? 2 : found, note.saidAt};
    };
    return rank(*this) > rank(other);
}
