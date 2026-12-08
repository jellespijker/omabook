#include "luatable.h"

#include <QByteArray>
#include <QString>
#include <algorithm>
#include <cmath>
#include <map>

using namespace Qt::StringLiterals;

namespace {

constexpr int deepest = 64;

[[nodiscard]] bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
[[nodiscard]] bool isDigit(char c) { return c >= '0' && c <= '9'; }
[[nodiscard]] bool isNameStart(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
[[nodiscard]] bool isNamePart(char c) { return isNameStart(c) || isDigit(c); }

// What a value read was: none when the text isn't data, nil when it says nil.
struct Value {
    bool ok = false;
    QVariant value; // invalid for nil
};

[[nodiscard]] Value failed() { return {}; }
[[nodiscard]] Value of(QVariant value) { return {.ok = true, .value = std::move(value)}; }

// A number as a table's key: its digits, whole numbers without a point.
[[nodiscard]] QString keyOf(const QVariant &value) {
    if (value.typeId() == QMetaType::LongLong)
        return QString::number(value.toLongLong());
    return value.typeId() == QMetaType::Double ? QString::number(value.toDouble(), 'g', 17) : value.toString();
}

// Reads Lua's data from the start of the text to its end, one value at a time.
class Reader {
public:
    explicit Reader(QByteArrayView text) : m_text(text) {}

    [[nodiscard]] std::optional<QVariantMap> file() {
        skipBlank();
        if (word() == "return")
            m_at += 6;
        const Value read = value(0);
        skipBlank();
        if (!read.ok || m_at != m_text.size() || read.value.typeId() != QMetaType::QVariantMap)
            return std::nullopt;
        return read.value.toMap();
    }

private:
    [[nodiscard]] char peek(qsizetype ahead = 0) const { return m_at + ahead < m_text.size() ? m_text[m_at + ahead] : '\0'; }
    [[nodiscard]] bool atEnd() const { return m_at >= m_text.size(); }

    // The name starting here, without taking it.
    [[nodiscard]] QByteArrayView word() const {
        qsizetype end = m_at;
        while (end < m_text.size() && isNamePart(m_text[end]))
            ++end;
        return m_text.sliced(m_at, end - m_at);
    }

    // How many '=' stand between the brackets of a long bracket starting
    // here ("[[" is 0, "[==[" is 2); none when none starts here.
    [[nodiscard]] std::optional<qsizetype> longBracket() const {
        if (peek() != '[')
            return std::nullopt;
        qsizetype level = 0;
        while (peek(1 + level) == '=')
            ++level;
        return peek(1 + level) == '[' ? std::optional(level) : std::nullopt;
    }

    // The text of a long string or comment from its opening bracket on; none when it isn't closed.
    [[nodiscard]] std::optional<QByteArray> longText(qsizetype level) {
        m_at += level + 2;
        const QByteArray close = ']' + QByteArray(level, '=') + ']';
        const qsizetype end = m_text.indexOf(close, m_at);
        if (end < 0)
            return std::nullopt;
        // A newline right after the opening bracket is not part of the text.
        qsizetype from = m_at;
        if (peek() == '\r')
            from += peek(1) == '\n' ? 2 : 1;
        else if (peek() == '\n')
            ++from;
        QByteArray text = m_text.sliced(from, std::max<qsizetype>(end - from, 0)).toByteArray();
        m_at = end + close.size();
        return text;
    }

    void skipComment() {
        m_at += 2;
        if (const auto level = longBracket(); level && longText(*level))
            return;
        while (!atEnd() && peek() != '\n')
            ++m_at;
    }

    void skipBlank() {
        while (!atEnd()) {
            if (isSpace(peek()))
                ++m_at;
            else if (peek() == '-' && peek(1) == '-')
                skipComment();
            else
                return;
        }
    }

    [[nodiscard]] Value value(int depth) {
        skipBlank();
        const char c = peek();
        if (c == '{')
            return depth >= deepest ? failed() : table(depth + 1);
        if (c == '"' || c == '\'')
            return quoted();
        if (const auto level = longBracket()) {
            const auto text = longText(*level);
            return text ? of(QString::fromUtf8(*text)) : failed();
        }
        if (isDigit(c) || c == '-' || c == '.')
            return number();
        return named();
    }

    [[nodiscard]] Value named() {
        const QByteArrayView name = word();
        m_at += name.size();
        if (name == "true")
            return of(true);
        if (name == "false")
            return of(false);
        if (name == "nil")
            return of({});
        return failed();
    }

    [[nodiscard]] Value number() {
        qsizetype end = m_at + (peek() == '-' ? 1 : 0);
        while (end < m_text.size()
               && (isNamePart(m_text[end]) || m_text[end] == '.'
                   || ((m_text[end] == '-' || m_text[end] == '+') && (m_text[end - 1] == 'e' || m_text[end - 1] == 'E'))))
            ++end;
        const QByteArray digits = m_text.sliced(m_at, end - m_at).toByteArray();
        m_at = end;
        bool whole = false;
        const qint64 integer = digits.toLongLong(&whole, 0);
        if (whole)
            return of(integer);
        bool real = false;
        const double number = digits.toDouble(&real);
        return real && std::isfinite(number) ? of(number) : failed();
    }

    // One escape of a quoted string after its backslash, added to `into`; false for one Lua doesn't know.
    [[nodiscard]] bool escape(QByteArray &into) {
        static const std::map<char, char> plain{{'n', '\n'}, {'t', '\t'},  {'r', '\r'}, {'a', '\a'},  {'b', '\b'}, {'f', '\f'},
                                                {'v', '\v'}, {'\\', '\\'}, {'"', '"'},  {'\'', '\''}, {'\n', '\n'}};
        const char c = peek();
        ++m_at;
        if (const auto it = plain.find(c); it != plain.end()) {
            into += it->second;
            return true;
        }
        if (c == 'z') {
            while (!atEnd() && isSpace(peek()))
                ++m_at;
            return true;
        }
        if (c == 'x')
            return code(into, 16, 2);
        --m_at;
        return isDigit(c) && code(into, 10, 3);
    }

    // A byte written as up to `most` digits of `base`.
    [[nodiscard]] bool code(QByteArray &into, int base, int most) {
        qsizetype end = m_at;
        const auto isPart = [base](char c) { return isDigit(c) || (base == 16 && QByteArrayView("abcdefABCDEF").contains(c)); };
        while (end < m_text.size() && end - m_at < most && isPart(m_text[end]))
            ++end;
        bool ok = false;
        const int byte = m_text.sliced(m_at, end - m_at).toByteArray().toInt(&ok, base);
        m_at = end;
        if (!ok || byte > 255)
            return false;
        into += static_cast<char>(byte);
        return true;
    }

    [[nodiscard]] Value quoted() {
        const char quote = peek();
        ++m_at;
        QByteArray bytes;
        while (!atEnd() && peek() != quote) {
            const char c = peek();
            ++m_at;
            if (c == '\n')
                return failed();
            if (c != '\\')
                bytes += c;
            else if (!escape(bytes))
                return failed();
        }
        if (atEnd())
            return failed();
        ++m_at;
        return of(QString::fromUtf8(bytes));
    }

    // The key of an entry ("[k] =" or "name ="), taken; none for an entry that has none.
    [[nodiscard]] std::optional<Value> key(int depth) {
        if (peek() == '[' && !longBracket()) {
            ++m_at;
            Value read = value(depth);
            skipBlank();
            if (!read.ok || !read.value.isValid() || peek() != ']')
                return failed();
            ++m_at;
            skipBlank();
            if (peek() != '=')
                return failed();
            ++m_at;
            return read;
        }
        const QByteArrayView name = word();
        if (name.isEmpty() || !isNameStart(name.front()))
            return std::nullopt;
        qsizetype after = m_at + name.size();
        while (after < m_text.size() && isSpace(m_text[after]))
            ++after;
        if (after >= m_text.size() || m_text[after] != '=' || (after + 1 < m_text.size() && m_text[after + 1] == '='))
            return std::nullopt;
        m_at = after + 1;
        return of(QString::fromUtf8(name));
    }

    [[nodiscard]] Value table(int depth) {
        ++m_at;
        QVariantMap entries;
        qint64 position = 0;
        for (skipBlank(); peek() != '}'; skipBlank()) {
            if (atEnd())
                return failed();
            const auto named = key(depth);
            if (named && !named->ok)
                return failed();
            const Value read = value(depth);
            if (!read.ok)
                return failed();
            const QString at = named ? keyOf(named->value) : QString::number(++position);
            if (read.value.isValid())
                entries.insert(at, read.value);
            skipBlank();
            if (peek() == ',' || peek() == ';')
                ++m_at;
            else if (peek() != '}')
                return failed();
        }
        ++m_at;
        return of(entries);
    }

    QByteArrayView m_text;
    qsizetype m_at = 0;
};

} // namespace

std::optional<QVariantMap> LuaTable::parse(QByteArrayView text) { return Reader(text).file(); }

QVariantList LuaTable::listOf(const QVariant &table) {
    std::map<qint64, QVariant> numbered;
    const QVariantMap entries = table.toMap();
    for (const auto &[key, value] : entries.asKeyValueRange()) {
        bool whole = false;
        const qint64 number = key.toLongLong(&whole);
        if (whole)
            numbered.emplace(number, value);
    }
    QVariantList values;
    for (const auto &entry : numbered)
        values << entry.second;
    return values;
}
