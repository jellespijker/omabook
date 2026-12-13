#include "failure.h"

#include <QCoreApplication>
#include <QMetaEnum>
#include <algorithm>
#include <array>
#include <memory>
#include <span>

#include "failurewords.h"
#include "translator.h"

using namespace Qt::StringLiterals;

namespace {

using FailureWords::Wording;

// The pattern with %1, %2... replaced by the arguments in one pass, so an
// argument that itself holds a "%1" (a file's name can) stays as it is.
[[nodiscard]] QString filled(const QString &pattern, const QStringList &arguments) {
    QString result;
    result.reserve(pattern.size());
    for (qsizetype i = 0; i < pattern.size(); ++i) {
        const qsizetype number = i + 1 < pattern.size() && pattern.at(i) == '%' ? pattern.at(i + 1).digitValue() : -1;
        if (number < 1 || number > arguments.size()) {
            result += pattern.at(i);
            continue;
        }
        result += arguments.at(number - 1);
        ++i;
    }
    return result;
}

// The sentence of a code, from its area's table; null for one without.
[[nodiscard]] const Wording *wordingOf(Failure::Code code) {
    for (const std::span<const Wording> table : FailureWords::tables())
        if (const auto found = std::ranges::find(table, code, &Wording::code); found != table.end())
            return std::to_address(found);
    return nullptr;
}

} // namespace

QString Failure::codeName() const { return QString::fromLatin1(QMetaEnum::fromType<Code>().valueToKey(static_cast<int>(m_code))); }

std::optional<Failure> Failure::named(const QString &name, const QStringList &arguments) {
    bool known = false;
    const int code = QMetaEnum::fromType<Code>().keyToValue(name.toLatin1().constData(), &known);
    return known ? std::optional(Failure(static_cast<Code>(code), arguments)) : std::nullopt;
}

QString Failure::text() const {
    // Said words are not Omabook's, so there is nothing to translate.
    const Wording *const wording = wordingOf(m_code);
    if (m_code == Code::Said || wording == nullptr)
        return m_arguments.join(' ');
    const int count = static_cast<int>(m_count);
    const QString sentence = QCoreApplication::translate("Failure", wording->text, nullptr, count);
    // Without a translator (the command line, the MCP server) Qt hands back the
    // English source, which is a counted sentence's other form ("1 seconds");
    // the English catalog has its one form too.
    if (m_count >= 0 && sentence == QString::fromUtf8(wording->text).replace(u"%n"_s, QString::number(count)))
        return english();
    return filled(sentence, m_arguments);
}

QString Failure::english() const {
    const Wording *const wording = wordingOf(m_code);
    if (m_code == Code::Said || wording == nullptr)
        return m_arguments.join(' ');
    return filled(Translator::english(wording->text, static_cast<int>(m_count)).replace(u"%n"_s, QString::number(m_count)), m_arguments);
}
