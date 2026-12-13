#include "mcp.h"

// The tools of a phone's photos for a scan, through the hub (#390): each names
// the command (hubphonecommands), which asks the hub and prints JSON.

namespace {

using namespace Mcp;
using namespace Qt::StringLiterals;

[[nodiscard]] QStringList phoneAt(const QJsonObject &arguments) {
    QStringList words{u"hub"_s, u"phone"_s};
    if (const QString hub = arguments.value("hub"_L1).toString(); !hub.isEmpty())
        words << hub;
    return words;
}

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered = [] {
    const QString hub = u"The hub, as the user linked this computer to it (omabook hub add); none for the one hub it is linked to, or "
                        "this computer when it is the hub."_s;
    const QString answers =
        u"Answers {\"key\": whether a phone may send photos, \"url\": the address the user opens on their phone (empty without a "
        "key, or while the hub serves no phones and e-readers: the user chooses where they may reach it in the window, under Hubs), "
        "\"library\": the hub's library the photos are scanned into, \"waiting\": how many photos the phone sent wait to be read, "
        "\"reading\": whether they are being read now, \"last\": what the last reading came to (\"scan\", \"photos\", \"added\", "
        "\"waiting\", \"seen\", \"said\"; or \"failed\" and \"said\", the photos still waiting)}. "_s;
    registerTool({"hub_phone", "Show how a phone sends photos to the hub for a scan",
                  "The hub serves a page a phone's browser opens, no app needed, to take photos of books' back covers or of a shelf "
                  "and have the hub read them into a scan, as scan_start does: in the spot the page says, for barcodes or spines. "
                  "Each photo is made smaller and loses what the camera wrote in it (where it was taken) before the hub keeps it. "
                  "The scan reaches the user's computers when they sync with the hub, and what waits is settled as any scan's. "
                  "Spines are read by the hub's own model for seeing pictures, not this computer's: the user sets it with omabook hub ai "
                  "set --pictures or under Hubs in the window (omabook hub ai says how it stands); barcodes need no model. "
                      + answers + u"The url holds the key: give it to the user alone, never elsewhere."_s,
                  schema({{"hub", string(hub)}}), ReadOnly, [](const QJsonObject &arguments) { return command(phoneAt(arguments)); }});
    registerTool({"hub_phone_key", "Make or revoke the key a phone sends photos to the hub with",
                  "Makes the key in the address a phone opens to send the hub photos for a scan, anew: the address before stops "
                  "working. With \"revoke\", takes it away: no phone gets in until a key is made again. Only the hub's owner's "
                  "computers may. "
                      + answers,
                  schema({{"hub", string(hub)}, {"revoke", boolean("Take the key away instead of making one.")}}), Changes,
                  [](const QJsonObject &arguments) {
                      QStringList words = phoneAt(arguments);
                      words << (arguments.value("revoke"_L1).toBool() ? u"--revoke"_s : u"--new-key"_s);
                      return command(words);
                  }});
    return true;
}();

} // namespace
