#pragma once

#include <QJsonValue>
#include <QList>
#include <QString>
#include <expected>

#include "failure.h"

// The examples a plugin must pass (#314): tests.json in its folder, a list of
//   {"name": "feet become metres", "run": "convert", "arguments": ["5 ft"],
//    "expect": "1.52 m"}
// where "run" and "arguments" are what `omabook plugin run` takes, and
// "expect" is the whole answer. ScriptTools::test runs them.
namespace ScriptExamples {

struct Example {
    QString name, run;
    QJsonValue arguments; // undefined when none were given
    QJsonValue expect;
};

// The examples in the file; why not, when it isn't a list of at least one,
// each with a name of its own, a run, an expect and nothing else.
[[nodiscard]] std::expected<QList<Example>, Failure> read(const QString &file);

// Whether two answers are the same JSON: every key and item, and numbers by
// their value, however they were written (2 and 2.0).
[[nodiscard]] bool same(const QJsonValue &one, const QJsonValue &other);

} // namespace ScriptExamples
