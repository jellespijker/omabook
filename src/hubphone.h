#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QThread>
#include <expected>
#include <functional>
#include <memory>
#include <optional>

#include "deviceserver.h"
#include "failure.h"
#include "httpserver.h"
#include "hubplace.h"
#include "isbnlookup.h"
#include "phonephotos.h"

class HubDevices;
class HubKeeper;
class HubRequests;
class Library;

// Photos from a phone for a scan, through the hub (#390, story 50 of #369):
// a page the hub serves beside the catalog and KOReader's sync (HubDevices),
// where the reach chosen for them allows, that a phone's browser opens and
// takes photos with (PhonePage). No app, and no files copied by hand.
//
// Only a phone with the key gets in: a secret the hub makes when one of its
// owner's computers asks (and only they may ask: HubSession), kept in the
// hub's secrets (HubPlace::secret), never in a log, and given back only to
// them, in the address the phone opens: <where devices reach the hub>/phone/<key>.
// A key made anew turns the one before away; one revoked opens nothing. A
// request without the right key is refused before its body is read beyond
// what any request may bring (1 MiB); only a photo sent with it may be larger,
// up to largestPhoto.
//
// A photo the phone sends is let in as every photo is (ScanPhoto: made
// smaller, written anew from its pixels, nothing of where it was taken or
// with what) before anything keeps or reads it; what is no picture is
// refused. It then waits on the hub (PhonePhotos), with the spot the page
// said, with the others sent before it, in one request or many, until the
// phone says to read them: as barcodes, or as spines with the hub's model for
// seeing pictures. They are read off the daemon's thread, and then made one
// scan by the scan's own pipeline (ScanPipeline), in the keeper's turn
// (ADR 0013), in the library served to phones. The scan, its findings and its
// photos then reach the person's computers by their sync, as any scan does,
// and what waits there is settled in the window's review list.
//
// Asked over the daemon's socket, and through a computer's session (the owner's alone):
//   {"request": "phone"}: how it stands (status());
//   {"request": "phone-set", "new_key": true} or {"request": "phone-set", "revoke": true}: then how it stands.
class HubPhone {
public:
    struct Parts {
        std::reference_wrapper<HubKeeper> keeper;
        std::reference_wrapper<HubDevices> devices; // whose server it is served by, and whose library it scans into
        HubPlace place;
        IsbnLookup::Catalogs catalogs = {}; // the catalogs that are on, unless a test gives its own
    };

    // The largest photo a phone may send: more than a phone's camera makes.
    static constexpr qsizetype largestPhoto = qsizetype{32} * 1024 * 1024;

    // Served by `parts.devices` from its next follow() on.
    explicit HubPhone(Parts parts);
    ~HubPhone();
    HubPhone(const HubPhone &) = delete;
    HubPhone &operator=(const HubPhone &) = delete;
    HubPhone(HubPhone &&) = delete;
    HubPhone &operator=(HubPhone &&) = delete;

    // {"key": whether there is one, "url": the address a phone opens (empty without a key, or while the
    // hub serves no devices), "library": the hub's library scanned into, "waiting": how many photos
    // wait, "reading": whether they are being read, "last": what the last reading came to: {"scan", "photos",
    // "added", "waiting", "seen", "problems", "said"}, or {"failed", "said"} with the photos still waiting}.
    [[nodiscard]] QJsonObject status() const;
    [[nodiscard]] std::expected<QJsonObject, Failure> set(const QJsonObject &asked);
    // "phone" and "phone-set".
    void addTo(HubRequests &requests);

private:
    struct Read;

    [[nodiscard]] QString key() const;
    [[nodiscard]] bool isKey(QStringView given) const;
    [[nodiscard]] qsizetype bodies(const HttpRequest &head) const;
    [[nodiscard]] std::optional<HttpResponse> answer(const HttpRequest &request, Library &library);
    [[nodiscard]] HttpResponse take(const HttpRequest &request, Library &library);
    [[nodiscard]] HttpResponse state() const;
    [[nodiscard]] std::expected<void, Failure> read(bool spines);
    void finish(const Read &read);

    Parts m_parts;
    PhonePhotos m_photos;
    bool m_reading = false;
    QJsonObject m_last;
    std::unique_ptr<QThread> m_thread;
    QObject m_context; // on the daemon's thread, where what was read is written
};
