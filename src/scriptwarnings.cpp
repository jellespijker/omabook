// A reading of JavaScript just deep enough to tell a regular expression from a
// division, a comment and a string: its words and signs, and nothing of its
// grammar.
#include "scriptwarnings.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QStringList>
#include <algorithm>
#include <array>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// After these a / starts a regular expression, though they are words.
constexpr std::array beforeExpression{"return"_L1, "typeof"_L1, "instanceof"_L1, "in"_L1, "of"_L1,   "new"_L1,   "delete"_L1,
                                      "void"_L1,   "throw"_L1,  "case"_L1,       "do"_L1, "else"_L1, "yield"_L1, "await"_L1};
// The ) that closes what follows these ends no value: a statement follows.
constexpr std::array beforeCondition{"if"_L1, "while"_L1, "for"_L1, "with"_L1};

[[nodiscard]] bool inWord(QChar c) { return c.isLetterOrNumber() || c == u'_' || c == u'$' || c.isSurrogate() || c.isMark(); }

// What is wrong with one pattern, each kind once.
[[nodiscard]] QStringList wrongWith(QStringView pattern) {
    bool behind = false;
    bool property = false;
    bool named = false;
    bool inClass = false;
    for (qsizetype i = 0; i < pattern.size(); ++i) {
        const QChar c = pattern.at(i);
        if (c == u'\\') {
            const QStringView next = pattern.sliced(i + 1);
            property = property || next.startsWith(u"p{") || next.startsWith(u"P{");
            ++i;
        } else if (inClass) {
            inClass = c != u']';
        } else if (c == u'[') {
            inClass = true;
        } else if (const QStringView here = pattern.sliced(i); here.startsWith(u"(?<")) {
            const bool looks = here.startsWith(u"(?<=") || here.startsWith(u"(?<!");
            behind = behind || looks;
            named = named || !looks;
        }
    }
    QStringList wrong;
    if (behind)
        wrong << u"lookbehind, (?<=...) or (?<!...), is parsed and never matches"_s;
    if (property)
        wrong << u"\\p{...} is parsed and never matches; write the characters out, as in [A-Za-z\\u00C0-\\u024F]"_s;
    if (named)
        wrong << u"a named group, (?<name>...), leaves match.groups undefined; use numbered groups, match[1]"_s;
    return wrong;
}

class Scanner {
public:
    Scanner(QStringView script, QString file) : m_script(script), m_file(std::move(file)) {}

    [[nodiscard]] QList<ScriptWarnings::Warning> read() {
        if (m_script.startsWith(u"#!"))
            skipLine();
        while (m_at < m_script.size())
            step();
        return m_found;
    }

private:
    // Where an argument of RegExp is expected.
    enum class Call { None, Name, Open };

    [[nodiscard]] QChar peek(qsizetype ahead = 0) const { return m_at + ahead < m_script.size() ? m_script.at(m_at + ahead) : QChar(); }
    QChar take() {
        const QChar c = peek();
        m_line += c == u'\n' ? 1 : 0;
        ++m_at;
        return c;
    }

    void step() {
        const QChar c = peek();
        if (c.isSpace()) {
            take();
        } else if (c == u'/' && (peek(1) == u'/' || peek(1) == u'*')) {
            comment();
        } else if (c == u'/' && !m_afterValue && regularExpression()) {
            said(true);
        } else if (c == u'"' || c == u'\'' || c == u'`') {
            text(take());
        } else if (c.isDigit() || (c == u'.' && peek(1).isDigit())) {
            number();
        } else if (inWord(c)) {
            word();
        } else {
            sign();
        }
    }

    // What a string or a template holds, after the sign that opens it.
    void text(QChar opened) {
        if (opened == u'`')
            templated();
        else
            quoted(opened);
    }

    void number() {
        while (inWord(peek()) || peek() == u'.')
            take();
        said(true);
    }

    // A token that is no word and no sign of the kinds below.
    void said(bool value) {
        m_afterValue = value;
        m_afterDot = false;
        m_condition = false;
        m_call = Call::None;
    }

    void skipLine() {
        while (m_at < m_script.size() && peek() != u'\n')
            take();
    }
    void comment() {
        if (peek(1) == u'/') {
            skipLine();
            return;
        }
        m_at += 2;
        while (m_at < m_script.size() && !(peek() == u'*' && peek(1) == u'/'))
            take();
        m_at += 2;
    }

    void word() {
        const qsizetype start = m_at;
        while (m_at < m_script.size() && inWord(peek()))
            take();
        const QStringView name = m_script.sliced(start, m_at - start);
        const auto is = [name](QLatin1StringView one) { return name == one; };
        const bool property = m_afterDot;
        const bool condition = !property && (std::ranges::any_of(beforeCondition, is) || (m_condition && name == "await"_L1));
        said(property || !std::ranges::any_of(beforeExpression, is));
        m_condition = condition;
        if (name == "RegExp"_L1)
            m_call = Call::Name;
    }

    void sign() {
        const QChar c = take();
        // ++ and -- leave what came before: a value stays one.
        if ((c == u'+' || c == u'-') && peek() == c) {
            take();
            return;
        }
        const Call call = m_call;
        const bool condition = m_condition;
        said(c == u')' || c == u']');
        m_afterDot = c == u'.';
        if (c == u'(') {
            m_parentheses << condition;
            m_call = call == Call::Name ? Call::Open : Call::None;
        } else if (c == u')') {
            m_afterValue = m_parentheses.isEmpty() || !m_parentheses.takeLast();
        } else if (c == u'{') {
            m_braces << false;
        } else if (c == u'}' && !m_braces.isEmpty() && m_braces.takeLast()) {
            templated(); // the ${...} of a template is closed
        }
    }

    void found(const QString &pattern, int line) {
        for (const QString &message : wrongWith(pattern))
            m_found << ScriptWarnings::Warning{.file = m_file, .line = line, .message = message};
    }

    // A /.../ from here; false, and nothing taken, when the line ends first.
    bool regularExpression() {
        bool inClass = false;
        qsizetype end = m_at + 1;
        for (; end < m_script.size() && m_script.at(end) != u'\n'; ++end) {
            const QChar c = m_script.at(end);
            if (c == u'\\')
                ++end;
            else if (c == u'[')
                inClass = true;
            else if (c == u']')
                inClass = false;
            else if (c == u'/' && !inClass)
                break;
        }
        if (end >= m_script.size() || m_script.at(end) != u'/')
            return false;
        found(m_script.sliced(m_at + 1, end - m_at - 1).toString(), m_line);
        m_at = end + 1;
        while (m_at < m_script.size() && inWord(peek()))
            take();
        return true;
    }

    // What an escape in a string stands for, as far as it matters to a pattern:
    // \\ is one backslash, and a letter after one is only the letter.
    [[nodiscard]] QString escaped() {
        const QChar c = take();
        // How many hexadecimal digits follow: \xHH and \uHHHH.
        int digits = 0;
        if (c == u'x')
            digits = 2;
        else if (c == u'u' && peek() != u'{')
            digits = 4;
        if (digits == 0)
            return c == u'\n' ? QString() : QString(c);
        bool ok = false;
        const ushort code = m_script.sliced(m_at, std::min<qsizetype>(digits, m_script.size() - m_at)).toUShort(&ok, 16);
        if (!ok)
            return {c};
        m_at += digits;
        return {QChar(code)};
    }

    // The rest of a "..." or '...'; a pattern when it is what RegExp is given.
    void quoted(QChar quote) {
        const bool pattern = m_call == Call::Open;
        const int line = m_line;
        QString words;
        while (m_at < m_script.size() && peek() != quote && peek() != u'\n') {
            const QChar c = take();
            words += c == u'\\' ? escaped() : QString(c);
        }
        if (peek() == quote)
            take();
        if (pattern)
            found(words, line);
        said(true);
    }

    // The words of a template up to its end, or up to a ${ whose code is read as any.
    void templated() {
        const bool pattern = m_call == Call::Open;
        const int line = m_line;
        QString words;
        bool code = false;
        while (m_at < m_script.size() && !code && peek() != u'`') {
            const QChar c = take();
            if (c == u'\\') {
                words += escaped();
            } else if (c == u'$' && peek() == u'{') {
                take();
                code = true;
            } else {
                words += c;
            }
        }
        if (!code)
            take();
        if (pattern)
            found(words, line);
        said(!code);
        if (code)
            m_braces << true;
    }

    QStringView m_script;
    QString m_file;
    qsizetype m_at = 0;
    int m_line = 1;
    bool m_afterValue = false, m_afterDot = false, m_condition = false;
    Call m_call = Call::None;
    QList<bool> m_parentheses; // of each open (: whether it holds a condition
    QList<bool> m_braces;      // of each open {: whether it is a template's ${
    QList<ScriptWarnings::Warning> m_found;
};

} // namespace

QList<ScriptWarnings::Warning> ScriptWarnings::inScript(QStringView script, const QString &file) { return Scanner(script, file).read(); }

QList<ScriptWarnings::Warning> ScriptWarnings::inFolder(const QString &folder) {
    const QDir root(folder);
    QStringList scripts;
    QDirIterator files(folder, {u"*.js"_s, u"*.mjs"_s}, QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext())
        if (const QString relative = root.relativeFilePath(files.next()); !relative.startsWith(u"data/"_s))
            scripts << relative;
    scripts.sort();
    QList<Warning> found;
    for (const QString &script : std::as_const(scripts))
        if (QFile file(root.filePath(script)); file.open(QIODevice::ReadOnly))
            found += inScript(QString::fromUtf8(file.readAll()), script);
    return found;
}
