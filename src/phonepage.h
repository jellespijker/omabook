#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

// The page a phone's browser opens on the hub to send photos for a scan
// (#390), and what it says, in the language Omabook is in, as the catalog's
// pages are (OpdsRoutes). One page, no app: a field that asks the phone for
// its camera, the spot the photos show, whether barcodes or spines are read,
// and a button that has them read. Its script sends each photo as it is taken
// and asks how things stand, to the address it was served at and nowhere
// else; it fetches nothing from anywhere.
namespace PhonePage {

// A spot the photos may show: its id and its path as it is shown.
struct Spot {
    QString id;
    QString path;
};

// The page served at `base` ("/phone/<key>"), offering `spots`.
[[nodiscard]] QByteArray html(const QString &base, const QList<Spot> &spots);

// How the photos stand: how many wait, and whether some are being read.
[[nodiscard]] QString standing(qsizetype waiting, bool reading);
// What reading them came to: of how many photos, how many books were added,
// how many findings wait for the person, how many copies were there already.
struct Outcome {
    int photos = 0;
    int added = 0;
    int waiting = 0;
    int seen = 0;
};
[[nodiscard]] QString outcome(const Outcome &read);
// Reading them failed, for this reason: they still wait.
[[nodiscard]] QString unread(const QString &why);

} // namespace PhonePage
