#include "scriptplugincli.h"

#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStringList>
#include <print>

#include "pluginargument.h"

using namespace Qt::StringLiterals;

namespace {

// "main.js:3: ..." of an error or a warning, or its words alone.
[[nodiscard]] QString placed(const QJsonObject &where, const QString &kind = {}) {
    const QString file = where.value("file"_L1).toString();
    const QString message = kind + where.value("message"_L1).toString();
    return file.isEmpty() ? message : u"%1:%2: %3"_s.arg(file).arg(where.value("line"_L1).toInt()).arg(message);
}

void printLines(FILE *stream, const QJsonValue &lines) {
    for (const auto &line : lines.toArray())
        ScriptCli::print(stream, line.toString());
}

int check(const ScriptTools::Context &context, const QString &name, bool json) {
    const QJsonObject answer = ScriptTools::check(context, name);
    QStringList lines;
    if (!ScriptTools::failed(answer)) {
        QStringList has;
        const QJsonObject registered = answer.value("registered"_L1).toObject();
        for (auto it = registered.begin(); it != registered.end(); ++it)
            if (const qsizetype count = it.value().toArray().size())
                has << u"%1 %2"_s.arg(count).arg(it.key());
        lines << name + u" loads"_s + (has.isEmpty() ? u", and registers nothing"_s : u": "_s + has.join(u", "_s)) + u"."_s;
        const QStringList permissions = answer.value("permissions"_L1).toVariant().toStringList();
        if (!permissions.isEmpty())
            lines << u"It may: "_s + permissions.join(u", "_s) + u"."_s;
    }
    if (!json) {
        // Every error, not only the first, which `finish` says.
        const QJsonArray errors = answer.value("errors"_L1).toArray();
        for (qsizetype i = 1; i < errors.size(); ++i)
            ScriptCli::print(stderr, placed(errors.at(i).toObject()));
        printLines(stderr, answer.value("log"_L1));
        for (const auto &warning : answer.value("warnings"_L1).toArray())
            ScriptCli::print(stderr, placed(warning.toObject(), u"warning: "_s));
    }
    return ScriptCli::finish(answer, lines.join(u'\n'), json);
}

int run(const ScriptTools::Context &context, const QStringList &words, bool json) {
    const auto given = PluginArgument::parse(words.mid(3));
    if (!given) {
        ScriptCli::print(stderr, u"The arguments aren't valid JSON: "_s + given.error());
        return 1;
    }
    const QJsonObject answer = ScriptTools::run(context, words.at(1), words.at(2), *given);
    if (!json) {
        printLines(stderr, answer.value("log"_L1));
        printLines(stdout, answer.value("said"_L1));
    }
    return ScriptCli::finish(answer, ScriptCli::pretty(answer.value("result"_L1)), json);
}

// A value on one line, as JSON, so that "2" and 2 are told apart.
[[nodiscard]] QString asJson(const QJsonValue &value) {
    const QByteArray wrapped = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(wrapped.mid(1, wrapped.size() - 2));
}

int test(const ScriptTools::Context &context, const QString &name, bool json) {
    const QJsonObject answer = ScriptTools::test(context, name);
    QStringList lines;
    for (const auto &value : answer.value("cases"_L1).toArray()) {
        const QJsonObject example = value.toObject();
        if (example.value("ok"_L1).toBool())
            continue;
        lines << u"FAIL "_s + example.value("name"_L1).toString();
        lines << u"  expected: "_s + asJson(example.value("expected"_L1));
        lines << u"  actual:   "_s
                     + (example.contains("error"_L1) ? example.value("error"_L1).toString() : asJson(example.value("actual"_L1)));
    }
    if (answer.contains("cases"_L1))
        lines << u"%1 passed, %2 failed."_s.arg(answer.value("passed"_L1).toInt()).arg(answer.value("failed"_L1).toInt());
    return ScriptCli::finish(answer, lines.join(u'\n'), json);
}

} // namespace

QString ScriptCli::installedAs(const QJsonObject &answer, const QString &name) {
    if (!answer.value("waits"_L1).toArray().isEmpty())
        return answer.value("next"_L1).toString();
    return answer.value("enabled"_L1).toBool() ? name + u" is on."_s
                                               : u"It is off. Switch it on with: omabook plugins enable folder:"_s + name;
}

QString ScriptCli::standing(const QJsonObject &plugin) {
    if (!plugin.value("waits"_L1).toArray().isEmpty())
        return u"waits"_s;
    if (!plugin.value("enabled"_L1).toBool())
        return u"off"_s;
    return plugin.value("running"_L1).toBool() ? u"on"_s : u"broken"_s;
}

std::optional<int> ScriptCli::switched(const QCommandLineParser &parser, const ScriptTools::Context &context) {
    const QStringList words = parser.positionalArguments();
    const QString action = words.value(0);
    if (action != "enable"_L1 && action != "disable"_L1)
        return std::nullopt;
    if (words.size() < 2) {
        print(stderr, u"Usage: omabook plugin "_s + action + u" <name>"_s);
        return 1;
    }
    const bool on = action == "enable"_L1;
    const auto approval = parser.isSet(u"yes"_s) ? ScriptTools::Approval::Given : ScriptTools::Approval::NotGiven;
    const QJsonObject answer = ScriptTools::enable(context, words.at(1), on, approval);
    QStringList lines;
    if (const QStringList approved = answer.value("approved"_L1).toVariant().toStringList(); !approved.isEmpty())
        lines << u"Approved "_s + words.at(1) + u" to use: "_s + approved.join(u", "_s) + u"."_s;
    lines << words.at(1) + (on ? u" is on."_s : u" is off."_s);
    return finish(answer, ScriptTools::failed(answer) ? QString() : lines.join(u'\n'), parser.isSet(u"json"_s));
}

void ScriptCli::print(FILE *stream, const QString &text) {
    std::println(stream, "{}", text.toLocal8Bit().constData());
    std::fflush(stream);
}

QString ScriptCli::pretty(const QJsonValue &value) {
    if (value.isString())
        return value.toString();
    if (value.isObject() || value.isArray()) {
        const QJsonDocument document = value.isArray() ? QJsonDocument(value.toArray()) : QJsonDocument(value.toObject());
        return QString::fromUtf8(document.toJson(QJsonDocument::Indented)).trimmed();
    }
    return value.isNull() || value.isUndefined() ? QString() : value.toVariant().toString();
}

int ScriptCli::finish(const QJsonObject &answer, const QString &text, bool json) {
    if (json)
        print(stdout, pretty(answer));
    else if (!text.isEmpty())
        print(stdout, text);
    if (ScriptTools::failed(answer) && !json)
        print(stderr, answer.value("error"_L1).toString());
    return ScriptTools::failed(answer) ? 1 : 0;
}

std::optional<int> ScriptCli::tryOut(const QCommandLineParser &parser, const ScriptTools::Context &context) {
    const QStringList words = parser.positionalArguments();
    const QString action = words.value(0);
    const bool json = parser.isSet(u"json"_s);
    const bool running = action == "run"_L1;
    if (!running && action != "check"_L1 && action != "test"_L1)
        return std::nullopt;
    if (words.size() < (running ? 3 : 2)) {
        print(stderr, u"Usage: omabook plugin "_s
                          + (running ? u"run <name> <function | metadata:<source> | command:<id> | catalog:<format> | "
                                       "importer:<name> | event:<name>> [json | -]"_s
                                     : action + u" <name>"_s));
        return 1;
    }
    if (running)
        return run(context, words, json);
    return action == "check"_L1 ? check(context, words.at(1), json) : test(context, words.at(1), json);
}
