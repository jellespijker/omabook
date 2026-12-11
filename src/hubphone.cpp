#include "hubphone.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QUrl>
#include <algorithm>
#include <memory>
#include <vector>

#include "barcodereader.h"
#include "graph.h"
#include "hubdevices.h"
#include "hubkeeper.h"
#include "hubrequests.h"
#include "library.h"
#include "log.h"
#include "phonepage.h"
#include "scanpipeline.h"
#include "scans.h"
#include "settings.h"
#include "spinereader.h"
#include "spots.h"

using namespace Qt::StringLiterals;

namespace {

// The secret's name among the hub's (HubPlace::secret).
constexpr auto keyName = "phone-key";
// What any other request may bring, as the server takes it unless told (HttpServer).
constexpr qsizetype anyBody = qsizetype{1024} * 1024;

// 32 bytes from the system's randomness, as an address can carry them.
[[nodiscard]] QString madeKey() {
    QByteArray bytes(32, '\0');
    for (char &byte : bytes)
        byte = static_cast<char>(QRandomGenerator::system()->bounded(256));
    return QString::fromLatin1(bytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

// Whether the two are the same, taking as long whichever byte differs, so
// that how long a refusal takes tells nothing of the key.
[[nodiscard]] bool same(QByteArrayView given, QByteArrayView key) {
    if (given.size() != key.size())
        return false;
    unsigned char differs = 0;
    for (qsizetype at = 0; at < key.size(); ++at)
        differs |= static_cast<unsigned char>(given[at] ^ key[at]);
    return differs == 0;
}

[[nodiscard]] HttpResponse json(int status, const QJsonObject &object) {
    HttpResponse response = HttpResponse::json(status, QJsonDocument(object).toJson(QJsonDocument::Compact));
    response.headers.insert("Cache-Control", "no-store");
    return response;
}

[[nodiscard]] HttpResponse refused(const Failure &why, int status) { return json(status, {{"said", why.text()}}); }

// The page: kept nowhere, shown in no other's frame, and allowed to talk to its own hub alone.
[[nodiscard]] HttpResponse page(const QByteArray &html) {
    return {200,
            "text/html; charset=utf-8",
            html,
            {},
            {{"Cache-Control", "no-store"},
             {"Referrer-Policy", "no-referrer"},
             {"X-Content-Type-Options", "nosniff"},
             {"Content-Security-Policy", "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
                                         "connect-src 'self'; form-action 'none'; frame-ancestors 'none'; base-uri 'none'"}}};
}

[[nodiscard]] QList<PhonePage::Spot> spotsOf(const Library &library) {
    const SpotTree tree(library);
    QList<PhonePage::Spot> spots;
    for (const Spot &spot : tree.all())
        spots << PhonePage::Spot{.id = spot.id, .path = tree.pathText(spot.id)};
    return spots;
}

// What reading came to, as status() says it.
[[nodiscard]] QJsonObject outcomeOf(const ScanPipeline::Ran &ran) {
    PhonePage::Outcome counted{.photos = static_cast<int>(ran.scan.photos.size())};
    for (const Scans::Finding &finding : ran.scan.findings) {
        counted.added += finding.state == Scans::Finding::State::Added ? 1 : 0;
        counted.waiting += finding.state == Scans::Finding::State::Waiting ? 1 : 0;
        counted.seen += finding.state == Scans::Finding::State::Seen ? 1 : 0;
    }
    return {{"scan", ran.scan.id},
            {"photos", counted.photos},
            {"added", counted.added},
            {"waiting", counted.waiting},
            {"seen", counted.seen},
            {"problems", QJsonArray::fromStringList(ran.problems)},
            {"said", PhonePage::outcome(counted)}};
}

} // namespace

// Photos taken to be read, and what was read in each, in their order, or why not.
struct HubPhone::Read {
    QList<PhonePhotos::Waiting> which;
    std::vector<ScanPhoto> photos;
    bool spines = false;
    std::expected<QList<QList<Scans::Reading>>, Failure> readings = QList<QList<Scans::Reading>>{};
};

HubPhone::HubPhone(Parts parts) : m_parts(std::move(parts)), m_photos(QDir(m_parts.place.state()).filePath(u"phone"_s)) {
    m_parts.devices.get().serveAlso({.answer = [this](const HttpRequest &request, Library &library) { return answer(request, library); },
                                     .bodies = [this](const HttpRequest &head) { return bodies(head); }});
}

HubPhone::~HubPhone() {
    // What it reads is let go of; what it read is written by no one.
    if (m_thread)
        m_thread->wait();
}

QString HubPhone::key() const {
    const auto kept = m_parts.place.secret(QString::fromLatin1(keyName));
    return kept ? QString::fromUtf8(*kept).trimmed() : QString();
}

bool HubPhone::isKey(QStringView given) const {
    const QString key = this->key();
    return !key.isEmpty() && same(given.toUtf8(), key.toUtf8());
}

qsizetype HubPhone::bodies(const HttpRequest &head) const {
    const QStringList parts = head.path.split(u'/');
    const bool photo = head.method == "POST" && parts.size() == 4 && parts.at(1) == "phone"_L1 && parts.at(3) == "photos"_L1;
    return photo && isKey(parts.at(2)) ? largestPhoto : anyBody;
}

std::optional<HttpResponse> HubPhone::answer(const HttpRequest &request, Library &library) {
    if (request.path != "/phone"_L1 && !request.path.startsWith("/phone/"_L1))
        return std::nullopt;
    // "", "phone", the key, and what is asked of it.
    const QStringList parts = request.path.split(u'/');
    if (parts.size() > 4 || !isKey(parts.value(2))) {
        qCInfo(lcHub).noquote() << "A phone at" << request.peer.toString() << "was refused: it had no key, or not the hub's.";
        return HttpResponse{403, "text/plain; charset=utf-8", "Forbidden", {}, {}};
    }
    const QString what = parts.value(3);
    const bool get = request.method == "GET" || request.method == "HEAD";
    if (what.isEmpty() && get)
        return page(PhonePage::html(u"/phone/"_s + parts.at(2), spotsOf(library)));
    if (what == "state"_L1 && get)
        return state();
    if (what == "photos"_L1 && request.method == "POST")
        return take(request, library);
    if (what == "read"_L1 && request.method == "POST") {
        if (const auto reading = read(request.query.queryItemValue(u"spines"_s) == "1"_L1); !reading)
            return refused(reading.error(), 409);
        const qsizetype waiting = m_photos.waiting().size();
        return json(202, {{"waiting", static_cast<qint64>(waiting)}, {"reading", true}, {"standing", PhonePage::standing(waiting, true)}});
    }
    return HttpResponse{404, "text/plain; charset=utf-8", "Not found", {}, {}};
}

HttpResponse HubPhone::take(const HttpRequest &request, Library &library) {
    const QString spot = request.query.queryItemValue(u"spot"_s, QUrl::FullyDecoded);
    if (!spot.isEmpty() && !SpotTree(library).spot(spot))
        return refused(Failure(Failure::Code::NoSuchSpot, {spot}), 400);
    // Let in before anything keeps or reads it: what the phone sent is kept nowhere as it came.
    const auto photo = ScanPhoto::admit(request.body, u"photo"_s);
    if (!photo)
        return refused(photo.error(), 415);
    const auto waiting = m_photos.keep(*photo, spot);
    if (!waiting)
        return refused(waiting.error(), waiting.error().code() == Failure::Code::HubPhoneFull ? 409 : 500);
    qCInfo(lcHub).noquote() << "A phone sent a photo for a scan;" << *waiting << "wait to be read.";
    return json(
        201, {{"waiting", static_cast<qint64>(*waiting)}, {"reading", m_reading}, {"standing", PhonePage::standing(*waiting, m_reading)}});
}

HttpResponse HubPhone::state() const {
    const qsizetype waiting = m_photos.waiting().size();
    return json(200, {{"waiting", static_cast<qint64>(waiting)},
                      {"reading", m_reading},
                      {"standing", PhonePage::standing(waiting, m_reading)},
                      {"said", m_reading ? QString() : m_last.value("said"_L1).toString()}});
}

std::expected<void, Failure> HubPhone::read(bool spines) {
    if (m_reading)
        return std::unexpected(Failure(Failure::Code::HubPhoneReading));
    auto taken = std::make_shared<Read>(Read{.which = m_photos.waiting(), .photos = {}, .spines = spines});
    if (taken->which.isEmpty())
        return std::unexpected(Failure(Failure::Code::HubPhoneNoneWaiting));
    auto photos = m_photos.photos(taken->which);
    if (!photos)
        return std::unexpected(photos.error());
    taken->photos = std::move(*photos);
    if (m_thread)
        m_thread->wait();
    m_reading = true;
    qCInfo(lcHub).noquote() << "Reading" << std::ssize(taken->photos) << "photos from a phone for" << (spines ? "spines." : "barcodes.");
    // Off the daemon's thread: a model reading spines takes its time, and the hub answers meanwhile.
    m_thread.reset(QThread::create([this, taken, settings = m_parts.place.settings()] {
        const Settings seeing(settings);
        const Scans::Reader reader = taken->spines ? SpineReader::with(seeing) : Scans::Reader(BarcodeReader::read);
        QList<QList<Scans::Reading>> readings;
        for (const ScanPhoto &photo : taken->photos) {
            auto seen = reader(photo);
            if (!seen) {
                taken->readings = std::unexpected(seen.error());
                break;
            }
            readings << *std::move(seen);
        }
        if (taken->readings)
            taken->readings = readings;
        QMetaObject::invokeMethod(&m_context, [this, taken] { finish(*taken); }, Qt::QueuedConnection);
    }));
    m_thread->start();
    return {};
}

void HubPhone::finish(const Read &read) {
    m_reading = false;
    if (!read.readings) {
        qCWarning(lcHub).noquote() << "The photos from a phone couldn't be read, and still wait:" << read.readings.error().english();
        m_last = {{"failed", true}, {"said", PhonePage::unread(read.readings.error().text())}};
        return;
    }
    // The pipeline asks for each photo's readings in turn: those read already, as they were.
    const QList<QList<Scans::Reading>> &readings = *read.readings;
    const Scans::Reader readAlready = [&read, &readings](const ScanPhoto &photo) -> std::expected<QList<Scans::Reading>, Failure> {
        const auto at = std::ranges::find_if(read.photos, [&photo](const ScanPhoto &one) { return &one == &photo; });
        return readings.value(std::distance(read.photos.begin(), at));
    };
    QStringList spots;
    for (const PhonePhotos::Waiting &one : read.which)
        spots << one.spot;
    std::optional<ScanPipeline::Ran> ran;
    const auto done = m_parts.keeper.get().write(
        m_parts.devices.get().library(), HubKeeper::Moment::None, [&](Library &library) -> std::expected<QJsonObject, Failure> {
            auto made = ScanPipeline::run(library, read.photos, readAlready, m_parts.catalogs, spots);
            if (!made)
                return std::unexpected(made.error());
            // How each book that gained a copy is held, as the graph says it, as the command does.
            for (const Scans::Came &came : Scans::books(library, made->scan))
                Graph(library).bookNode(came.book);
            ran = *std::move(made);
            return QJsonObject();
        });
    if (!done) {
        qCWarning(lcHub).noquote() << "The photos from a phone couldn't be made a scan, and still wait:" << done.error().english();
        m_last = {{"failed", true}, {"said", PhonePage::unread(done.error().text())}};
        return;
    }
    m_photos.forget(read.which);
    m_last = outcomeOf(*ran);
    qCInfo(lcHub).noquote() << "The photos from a phone are scan" << ran->scan.id << "in" << m_parts.devices.get().library();
}

QJsonObject HubPhone::status() const {
    const QString key = this->key();
    const QString at = m_parts.devices.get().reachedAt();
    return {{"key", !key.isEmpty()},
            {"url", key.isEmpty() || at.isEmpty() ? QString() : at + u"/phone/"_s + key},
            {"library", m_parts.devices.get().library()},
            {"waiting", static_cast<qint64>(m_photos.waiting().size())},
            {"reading", m_reading},
            {"last", m_last}};
}

std::expected<QJsonObject, Failure> HubPhone::set(const QJsonObject &asked) {
    static const QStringList known{u"request"_s, u"computer"_s, u"new_key"_s, u"revoke"_s};
    for (const QString &said : asked.keys())
        if (!known.contains(said))
            return std::unexpected(Failure(Failure::Code::HubPhoneChoice, {said}));
    const bool anew = asked.value("new_key"_L1).toBool();
    const bool revoke = asked.value("revoke"_L1).toBool();
    if (anew == revoke)
        return std::unexpected(Failure(Failure::Code::HubPhoneChoice, {anew ? u"new_key, revoke"_s : QString()}));
    const QString name = QString::fromLatin1(keyName);
    if (revoke) {
        m_parts.place.forgetSecret(name);
        qCInfo(lcHub).noquote() << "The phone's key was revoked by" << asked.value("computer"_L1).toString();
    } else if (const auto kept = m_parts.place.keepSecret(name, madeKey().toUtf8()); !kept) {
        return std::unexpected(kept.error());
    } else {
        qCInfo(lcHub).noquote() << "A key for a phone was made for" << asked.value("computer"_L1).toString();
    }
    return status();
}

void HubPhone::addTo(HubRequests &requests) {
    requests.add(u"phone"_s, [this](const QJsonObject &, HubKeeper &) -> std::expected<QJsonObject, Failure> { return status(); });
    requests.add(u"phone-set"_s, [this](const QJsonObject &asked, HubKeeper &) { return set(asked); });
}
