#pragma once

#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <optional>
#include <utility>

#include "failurecode.h"

// Why something the layers below the front ends were asked couldn't be done,
// as a code and the words that fill it in (a file's name, a catalog's, the
// system's own reason), never as a sentence (ADR 0005). It is worded where it
// is shown, by text(): in the desktop's language in the window, which installs
// the translator, and in English on the command line and to MCP clients, which
// don't. The codes are kept by area in failurecode<area>.h, their sentences
// beside them in failure<area>.cpp and in the catalogs (src/i18n), so a new
// code is a line in its area's two files and in the five catalogs (#415).
class Failure {
public:
    using Code = FailureCodes::Code;

    // An empty one says nothing; it is only there for Qt's containers and signals.
    Failure() = default;
    Failure(Code code, QStringList arguments, qint64 count = -1) : m_code(code), m_arguments(std::move(arguments)), m_count(count) {}
    explicit Failure(Code code) : m_code(code) {}
    [[nodiscard]] static Failure said(const QString &words) { return {Code::Said, {words}}; }
    // The failure of the code named `name` (codeName()) with these arguments, as another Omabook told it; none for a name unknown here.
    [[nodiscard]] static std::optional<Failure> named(const QString &name, const QStringList &arguments);

    [[nodiscard]] Code code() const { return m_code; }
    // The code's own name ("HubWorkUnfinished"): what a report tells it by, with none of its words.
    [[nodiscard]] QString codeName() const;
    [[nodiscard]] const QStringList &arguments() const { return m_arguments; }
    // The sentence, in the language of the translator installed (English without one).
    [[nodiscard]] QString text() const;
    // The sentence in English whatever translator is installed, for the log.
    [[nodiscard]] QString english() const;

    bool operator==(const Failure &) const = default;

private:
    Code m_code = Code::Said;
    QStringList m_arguments;
    qint64 m_count = -1; // the number a counted sentence's %n stands for
};

Q_DECLARE_METATYPE(Failure)
