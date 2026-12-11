#include "hubphonecommands.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <print>
#include <tuple>

#include "qrcode.h"

using namespace Qt::StringLiterals;

namespace {

void printLine(FILE *stream, const QString &text) {
    std::println(stream, "{}", qPrintable(text));
    std::ignore = fflush(stream); // Nothing better to do when the terminal is gone.
}

int failLine(const QString &why) {
    printLine(stderr, why);
    return 1;
}

// The code drawn in the terminal, two rows of modules a line, its light
// modules lit as a dark terminal shows them, with the margin a reader looks for.
void printCode(const QString &address) {
    const auto code = QrCode::of(address.toUtf8());
    if (!code)
        return;
    constexpr int margin = 2;
    const auto light = [&code](int x, int y) { return !code->dark(x, y); };
    for (int y = -margin; y < code->size() + margin; y += 2) {
        QString line;
        for (int x = -margin; x < code->size() + margin; ++x) {
            const bool top = light(x, y);
            const bool bottom = light(x, y + 1);
            line += top && bottom ? u'█' : top ? u'▀' : bottom ? u'▄' : u' ';
        }
        printLine(stdout, line);
    }
}

void printPhone(const QJsonObject &phone, const QString &host) {
    const QString on = host.isEmpty() ? QString() : u" "_s + host;
    if (!phone["key"_L1].toBool()) {
        printLine(stdout, u"No phone may send photos to the hub. Make a key for one: omabook hub phone%1 --new-key"_s.arg(on));
    } else if (const QString url = phone["url"_L1].toString(); url.isEmpty()) {
        printLine(stdout, u"The hub has a key for a phone, but serves no phones yet: choose where they may reach it in the window, "
                          "under Hubs, Phones and e-readers."_s);
    } else {
        printLine(stdout, u"Open this address on your phone to send photos for a scan of the hub's library %1:"_s.arg(
                              phone["library"_L1].toString()));
        printLine(stdout, url);
        printCode(url);
        printLine(stdout, u"Whoever has the address can send the hub photos, until you revoke it: omabook hub phone%1 --revoke"_s.arg(on));
    }
    if (phone["reading"_L1].toBool())
        printLine(stdout, u"The photos sent are being read."_s);
    else if (const int waiting = phone["waiting"_L1].toInt(); waiting > 0)
        printLine(stdout, u"Photos waiting to be read: %1."_s.arg(waiting));
    if (const QString said = phone["last"_L1]["said"_L1].toString(); !said.isEmpty())
        printLine(stdout, u"Last read: %1"_s.arg(said));
}

} // namespace

void addHubPhoneOptions(QCommandLineParser &parser) {
    parser.addOption({u"new-key"_s, u"With phone: make the phone's key anew; the address before stops working."_s});
    parser.addOption({u"revoke"_s, u"With phone: take the phone's key away; its address stops working."_s});
}

int runHubPhoneCommand(const QStringList &words, const QCommandLineParser &parser,
                       const std::function<HubClient::Ask(const QString &host)> &ask) {
    if (words.size() > 1 || (parser.isSet(u"new-key"_s) && parser.isSet(u"revoke"_s)))
        return failLine(u"Usage: omabook hub phone [<host>] [--new-key | --revoke] [--json]"_s);
    const QString host = words.value(0);
    QJsonObject request{{"request", "phone"}};
    if (parser.isSet(u"new-key"_s))
        request = {{"request", "phone-set"}, {"new_key", true}};
    if (parser.isSet(u"revoke"_s))
        request = {{"request", "phone-set"}, {"revoke", true}};
    const auto answer = HubClient::asked(host, ask(host), request);
    if (!answer)
        return failLine(answer.error().text());
    if (parser.isSet(u"json"_s))
        printLine(stdout, QString::fromUtf8(QJsonDocument(*answer).toJson(QJsonDocument::Indented)).trimmed());
    else
        printPhone(*answer, host);
    return 0;
}
