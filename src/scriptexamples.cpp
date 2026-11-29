#include "scriptexamples.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <algorithm>

#include "scriptplugins.h"
#include "scripttools.h"

using namespace Qt::StringLiterals;

namespace {

// One case of the file, `at` counting from 1.
[[nodiscard]] std::expected<ScriptExamples::Example, Failure> example(const QJsonValue &value, qsizetype at) {
    const QJsonObject given = value.toObject();
    const QString which = QString::number(at);
    for (const QString &key : given.keys())
        if (!QStringList{u"name"_s, u"run"_s, u"arguments"_s, u"expect"_s}.contains(key))
            return std::unexpected(Failure(Failure::Code::ExampleUnknownKey, {which, key}));
    const QString name = given.value("name"_L1).toString();
    const QString run = given.value("run"_L1).toString();
    if (name.isEmpty() || run.isEmpty() || !given.contains("expect"_L1))
        return std::unexpected(Failure(Failure::Code::ExampleIncomplete, {which}));
    return ScriptExamples::Example{.name = name, .run = run, .arguments = given.value("arguments"_L1), .expect = given.value("expect"_L1)};
}

[[nodiscard]] bool sameList(const QJsonArray &one, const QJsonArray &other) {
    if (one.size() != other.size())
        return false;
    for (qsizetype i = 0; i < one.size(); ++i)
        if (!ScriptExamples::same(one.at(i), other.at(i)))
            return false;
    return true;
}

[[nodiscard]] bool sameObject(const QJsonObject &one, const QJsonObject &other) {
    if (one.keys() != other.keys())
        return false;
    return std::ranges::all_of(one.keys(), [&](const QString &key) { return ScriptExamples::same(one.value(key), other.value(key)); });
}

// One case run in a throwaway place, as the report has it.
[[nodiscard]] QJsonObject tried(const ScriptTools::Context &context, const QString &plugin, const ScriptExamples::Example &example) {
    ScriptTools::Context throwaway = context;
    throwaway.throwaway = true;
    const QJsonObject answer = ScriptTools::run(throwaway, plugin, example.run, example.arguments);
    const QJsonValue actual = answer.value("result"_L1).isUndefined() ? QJsonValue() : answer.value("result"_L1);
    const bool passed = !ScriptTools::failed(answer) && ScriptExamples::same(actual, example.expect);
    QJsonObject report{{"name", example.name}, {"run", example.run}, {"ok", passed}, {"expected", example.expect}, {"actual", actual}};
    if (!example.arguments.isUndefined())
        report.insert("arguments"_L1, example.arguments);
    if (ScriptTools::failed(answer))
        report.insert("error"_L1, answer.value("error"_L1));
    return report;
}

} // namespace

std::expected<QList<ScriptExamples::Example>, Failure> ScriptExamples::read(const QString &file) {
    QFile given(file);
    if (!given.open(QIODevice::ReadOnly))
        return std::unexpected(Failure(Failure::Code::ExamplesUnreadable, {file}));
    const QByteArray bytes = given.readAll();
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError)
        return std::unexpected(
            Failure::said(u"tests.json:%1: %2"_s.arg(bytes.first(error.offset).count('\n') + 1).arg(error.errorString())));
    if (!document.isArray() || document.array().isEmpty())
        return std::unexpected(Failure(Failure::Code::ExamplesNotAList));
    QList<Example> examples;
    QSet<QString> names;
    const QJsonArray cases = document.array();
    for (qsizetype i = 0; i < cases.size(); ++i) {
        const auto one = example(cases.at(i), i + 1);
        if (!one)
            return std::unexpected(one.error());
        if (names.contains(one->name))
            return std::unexpected(Failure(Failure::Code::ExampleNameTwice, {one->name}));
        names.insert(one->name);
        examples << *one;
    }
    return examples;
}

bool ScriptExamples::same(const QJsonValue &one, const QJsonValue &other) {
    if (one.isDouble() && other.isDouble())
        return one.toDouble() == other.toDouble();
    if (one.type() != other.type())
        return false;
    if (one.isArray())
        return sameList(one.toArray(), other.toArray());
    if (one.isObject())
        return sameObject(one.toObject(), other.toObject());
    return one == other;
}

QJsonObject ScriptTools::test(const Context &context, const QString &name) {
    const QString folder = context.folder.isEmpty() ? ScriptPlugins::defaultFolder() : context.folder;
    if (!validName(name) || !QFile::exists(folder + u'/' + name + u"/plugin.json"_s))
        return problem(Failure(Failure::Code::PluginNotThere, {name, folder}).text());
    const auto examples = ScriptExamples::read(folder + u'/' + name + u"/tests.json"_s);
    if (!examples)
        return problem(examples.error().text());
    QJsonArray cases;
    qsizetype passed = 0;
    for (const ScriptExamples::Example &example : *examples) {
        const QJsonObject report = tried(context, name, example);
        passed += report.value("ok"_L1).toBool() ? 1 : 0;
        cases << report;
    }
    const qsizetype failures = cases.size() - passed;
    QJsonObject answer{{"name", name}, {"ok", failures == 0}, {"passed", passed}, {"failed", failures}, {"cases", cases}};
    if (failures > 0)
        answer.insert("error"_L1, u"%1 of %2 examples failed."_s.arg(failures).arg(cases.size()));
    return answer;
}
