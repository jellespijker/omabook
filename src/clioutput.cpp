#include "clioutput.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <print>
#include <termios.h>
#include <tuple>
#include <unistd.h>

void CliOutput::print(FILE *stream, const QString &text) {
    std::println(stream, "{}", qPrintable(text));
    std::ignore = fflush(stream); // Nothing better to do when the terminal is gone.
}

int CliOutput::fail(const QString &why) {
    print(stderr, why);
    return 1;
}

int CliOutput::refuse(const Failure &failure, bool json, const QString &hint) {
    const QString why = hint.isEmpty() ? failure.text() : failure.text() + u' ' + hint;
    if (json)
        printJson(QJsonObject{{"error", why}, {"code", failure.codeName()}});
    return fail(why);
}

void CliOutput::printJson(const QJsonValue &value) {
    const QJsonDocument document = value.isArray() ? QJsonDocument(value.toArray()) : QJsonDocument(value.toObject());
    print(stdout, QString::fromUtf8(document.toJson(QJsonDocument::Indented)).trimmed());
}

QString CliOutput::readSecretLine() {
    termios before{};
    const bool terminal = isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &before) == 0;
    if (terminal) {
        termios quiet = before;
        quiet.c_lflag &= ~static_cast<tcflag_t>(ECHO);
        tcsetattr(STDIN_FILENO, TCSANOW, &quiet);
    }
    QFile input;
    QString line;
    if (input.open(stdin, QIODevice::ReadOnly))
        line = QString::fromUtf8(input.readAll()).trimmed();
    if (terminal) {
        tcsetattr(STDIN_FILENO, TCSANOW, &before);
        fputs("\n", stderr);
    }
    return line;
}
