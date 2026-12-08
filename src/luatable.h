#pragma once

#include <QByteArrayView>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <optional>

// A Lua table written as data (#422), as KOReader keeps a book's settings,
// highlights and place: `return { ["key"] = value, ... }`. Only what a data
// file holds is read (tables, strings, numbers, true, false and nil, and
// comments); anything else, such as a function call, makes it not one.
namespace LuaTable {

// The table the text returns (UTF-8, as Lua keeps its strings), its keys as
// strings: a number key as its digits ("1", "2", "0.5"), and an entry without
// a key by its place, from 1, as Lua numbers it. A nested table is a
// QVariantMap too, a string a QString, a number a double (a qint64 when whole)
// and true or false a bool; nil leaves the key out. None for text that isn't
// such a table, or holds tables nested deeper than 64.
[[nodiscard]] std::optional<QVariantMap> parse(QByteArrayView text);

// The values of a table kept as a list, `{[1] = a, [2] = b}`, in the order of
// their numbers; keys that aren't whole numbers are left out.
[[nodiscard]] QVariantList listOf(const QVariant &table);

} // namespace LuaTable
