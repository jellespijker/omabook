#include "reportscrub.h"

#include <QDir>
#include <QRegularExpression>
#include <QSysInfo>
#include <algorithm>
#include <ranges>

#include "reportwords.h"

using namespace Qt::StringLiterals;

namespace {

// Longer than any message worth reading, and short enough to look at quickly.
constexpr qsizetype longest = 2000;

// The file extensions kept: what a book, a library or the program may be in.
const QString extensions = u"(?:omanotebook|story|epub|pdf|mobi|azw3|azw|kfx|cbz|cbr|cb7|fbz|fb2|djvu|docx|doc|odt|rtf|txt|mdz|md"
                           u"|xhtml|html|htm|opf|xml|json|toml|ini|conf|csv|bib|db|sqlite|log|zip|png|jpeg|jpg|gif|webp|svg|opus"
                           u"|ogg|wav|mp3|m4b|cpp|qml|js|py|sh|so|bak|tmp|part|lock|sig|asc|pem|pub|key|service|desktop)"_s;

// Every shape there is, the first that fits where the message is being read
// winning. Each is a named group; what fits none is taken a character at a time.
const QRegularExpression &shapes() {
    static const QRegularExpression shape = [] {
        const QStringList kinds{
            // Said before, by this very pass.
            uR"((?<kept><(?:url|email|ip|id|token|isbn|num|str|user|host)>|\*\.%1(?![\p{L}\p{N}])|…))"_s.arg(extensions),
            // A line of a view in the program's own resources.
            uR"((?<own>qrc:/(?:[A-Za-z0-9_]+/)*[A-Za-z0-9_]+\.(?:qml|js)(?::[0-9]+){0,2}))"_s,
            // A quoted value; an apostrophe inside a word opens none.
            uR"re((?<quoted>(?<![\p{L}\p{N}])(?:"[^"]*(?:"|$)|'(?:[^'\n]|'(?=\p{L}))*'(?!\p{L})|`[^`]*(?:`|$)|“[^”]*(?:”|$)|‘[^’]*’(?!\p{L})|«[^»]*(?:»|$)|„[^“”]*(?:[“”]|$))))re"_s,
            uR"((?<url>[A-Za-z][A-Za-z0-9+.-]*://[^\s"'<>]+))"_s,
            uR"((?<email>[^\s@"'<>()\[\]:/=,;]+@[^\s@"'<>()\[\]:/,;]+))"_s,
            // A path: to the end of a file's name when one is in it, spaces and all, else to the next space.
            uR"re((?<path>(?:<library>|<path>|(?<![\p{L}\p{N}_<…])(?:~|\.\.?)?/(?=[^\s<…])))re"
            uR"re((?:(?:[^:"<>|\n]*?\.(?<ext>%1)(?![\p{L}\p{N}]))|[^\s:"<>|,;()]*)))re"_s.arg(extensions),
            uR"((?<id>[0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12}))"_s,
            uR"((?<jwt>eyJ[\w-]+\.[\w-]+\.[\w-]+))"_s,
            uR"((?<hex>(?<![0-9A-Za-z])[0-9A-Fa-f]{16,}(?![0-9A-Za-z])))"_s,
            uR"((?<isbn>(?<![0-9])(?:97[89](?:[ -]?[0-9]){10}|[0-9](?:[ -]?[0-9]){8}[ -]?[0-9Xx])(?![0-9A-Za-z])))"_s,
            uR"((?<ip>(?<![0-9.])[0-9]{1,3}(?:\.[0-9]{1,3}){3}(?![0-9.])|(?<![\w:])(?:(?:[0-9A-Fa-f]{1,4}:){3,}[0-9A-Fa-f]{0,4}|[0-9A-Fa-f]{0,4}::[0-9A-Fa-f:]*[0-9A-Fa-f])(?!\w)))"_s,
            // A key or a password hash: long, with digits among its letters.
            uR"((?<secret>(?<![\w+/=-])(?=[A-Za-z+/_=-]*[0-9])[A-Za-z0-9+/_=-]{20,}))"_s,
            uR"((?<file>[^\s/\\:"'<>|*(),;=]+\.(?<fileext>%1)(?![\p{L}\p{N}])))"_s.arg(extensions),
            uR"((?<number>[0-9]+(?:[.,][0-9]+)+|[0-9]{2,}))"_s,
            uR"((?<word>[\p{L}\p{M}\p{N}_]+(?:['’]\p{L}+)*))"_s,
            uR"((?<other>.))"_s,
        };
        return QRegularExpression(kinds.join(u'|'),
                                  QRegularExpression::UseUnicodePropertiesOption | QRegularExpression::DotMatchesEverythingOption);
    }();
    return shape;
}

// What a match that stands for a kind of thing is said as; empty for a word or
// a character, which are judged by themselves.
[[nodiscard]] QString placeholder(const QRegularExpressionMatch &match) {
    static const QList<std::pair<QString, QString>> kinds{{u"quoted"_s, u"<str>"_s}, {u"url"_s, u"<url>"_s},   {u"email"_s, u"<email>"_s},
                                                          {u"id"_s, u"<id>"_s},      {u"jwt"_s, u"<token>"_s}, {u"hex"_s, u"<token>"_s},
                                                          {u"isbn"_s, u"<isbn>"_s},  {u"ip"_s, u"<ip>"_s},     {u"secret"_s, u"<token>"_s},
                                                          {u"number"_s, u"<num>"_s}};
    for (const auto &[group, said] : kinds)
        if (match.hasCaptured(group))
            return said;
    return {};
}

// A path keeps where it begins, as far as that says nothing, and its file's extension.
[[nodiscard]] QString path(const QRegularExpressionMatch &match) {
    const QString whole = match.captured(u"path"_s);
    QString begins = u"<path>"_s;
    if (whole.startsWith(u'~'))
        begins = u"~"_s;
    else if (whole.startsWith(u"<library>"_s))
        begins = u"<library>"_s;
    const QString extension = match.captured(u"ext"_s);
    return extension.isEmpty() ? begins : begins + u"/*."_s + extension;
}

// One match as it may leave; `first` for the message's first word, whose
// capital is the sentence's and not a name's.
[[nodiscard]] QString said(const QRegularExpressionMatch &match, bool first) {
    if (match.hasCaptured(u"kept"_s) || match.hasCaptured(u"own"_s))
        return match.captured();
    if (match.hasCaptured(u"path"_s))
        return path(match);
    if (match.hasCaptured(u"file"_s))
        return u"*."_s + match.captured(u"fileext"_s);
    if (const QString kind = placeholder(match); !kind.isEmpty())
        return kind;
    if (match.hasCaptured(u"word"_s))
        return ReportWords::known(match.captured(), first) ? match.captured() : u"…"_s;
    const QChar character = match.captured().front();
    if (character.isSpace())
        return u" "_s;
    return character.unicode() < 128 && character.isPrint() ? match.captured() : QString();
}

// The folders and names of this computer, said by what they are, before the
// message is read: a library's folder may have spaces, and a name may be a word.
[[nodiscard]] QString placed(QString message, const ReportScrub::Place &place) {
    QStringList libraries = place.libraries;
    std::ranges::sort(libraries, std::ranges::greater{}, &QString::size); // one inside another first
    for (const QString &library : std::as_const(libraries))
        if (library.size() > 1)
            message.replace(library, u"<library>"_s);
    if (place.home.size() > 1)
        message.replace(place.home, u"~"_s);
    for (const QString &name : place.people) {
        if (name.size() < 2)
            continue;
        const QRegularExpression whole(u"(?<![\\p{L}\\p{N}<])"_s + QRegularExpression::escape(name) + u"(?![\\p{L}\\p{N}>])"_s,
                                       QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
        message.replace(whole, u"<user>"_s);
    }
    return message;
}

} // namespace

ReportScrub::Place ReportScrub::here(const QStringList &libraries, const QStringList &plugins) {
    const QString home = QDir::homePath();
    QStringList people{qEnvironmentVariable("USER"), qEnvironmentVariable("LOGNAME"), QSysInfo::machineHostName(), QDir(home).dirName()};
    people.removeDuplicates();
    return {.home = home, .libraries = libraries, .people = people, .plugins = plugins};
}

QString ReportScrub::text(const QString &message, const Place &place) {
    const QString read = placed(message.left(longest), place);
    QString result;
    bool first = true;
    for (auto matches = shapes().globalMatch(read); matches.hasNext();) {
        const QRegularExpressionMatch match = matches.next();
        result += said(match, first);
        first = first && !match.hasCaptured(u"word"_s) && !match.hasCaptured(u"quoted"_s);
    }
    static const QRegularExpression gaps(u"…(?:[ '’_-]*…)+"_s);
    static const QRegularExpression spaces(u" {2,}"_s);
    return result.replace(gaps, u"…"_s).replace(spaces, u" "_s).trimmed();
}

QString ReportScrub::sourceFile(const QString &file) {
    const bool own = file.startsWith(u"qrc:"_s);
    const QString name = file.section(u'/', -1);
    static const QRegularExpression compiled(u"\\A[A-Za-z0-9_]+\\.(?:cpp|h)\\z"_s);
    static const QRegularExpression view(u"\\A[A-Za-z0-9_]+\\.(?:qml|js)\\z"_s);
    return compiled.match(name).hasMatch() || (own && view.match(name).hasMatch()) ? name : QString();
}

QString ReportScrub::codeName(const QString &name) {
    static const QRegularExpression code(u"\\A[A-Za-z_~(][A-Za-z0-9_:<>()\\[\\]{},&*~ =+.-]{0,199}\\z"_s);
    return code.match(name).hasMatch() ? name : QString();
}

QString ReportScrub::plugin(const QString &name, const Place &place) {
    if (name.isEmpty())
        return {};
    return place.plugins.contains(name) ? name : u"other"_s;
}
