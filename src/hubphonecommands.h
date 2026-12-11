#pragma once

#include <QCommandLineParser>
#include <QString>
#include <QStringList>
#include <functional>

#include "hubclient.h"

// `omabook hub phone [<host>]` (#390): the address a phone opens to send the
// hub photos for a scan, with a QR code of it for the phone's camera, and how
// the photos it sent stand; --new-key makes the key in it anew (the address
// before stops working), --revoke takes it away. Asks the hub at <host>, or
// this one without (HubPhone).
void addHubPhoneOptions(QCommandLineParser &parser);
[[nodiscard]] int runHubPhoneCommand(const QStringList &words, const QCommandLineParser &parser,
                                     const std::function<HubClient::Ask(const QString &host)> &ask);
