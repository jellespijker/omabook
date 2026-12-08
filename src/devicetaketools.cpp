#include "mcp.h"

// The tool of taking back from an e-reader (#422): it names the command
// (devicetakecommands), which does the work and prints JSON, so the two
// can't come apart.

namespace {

using namespace Mcp;
using namespace Qt::StringLiterals;

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered =
    registerTool({"device_take", "Take back from an e-reader",
                  "Takes back from the e-reader mounted at a folder what was read on it: the highlights, notes and bookmarks made in "
                  "KOReader or in a Kobo's own reader, the place each book was read to (when later than the library's) and whether it was "
                  "finished. Each book "
                  "is matched to the library's by its file, then its title and authors. Nothing is taken twice, and one the user "
                  "removed since isn't brought back. Says, per book, what was taken, and which books weren't, with a code: "
                  "NotInLibrary for a book the library doesn't have, SidecarUnreadable for KOReader's file and KoboUnreadable for a Kobo's "
                  "database that can't be read. "
                  "dry_run says the same and changes nothing.",
                  schema({{"folder", string("The folder the e-reader is mounted at, such as /run/media/<user>/KOBOeReader.")},
                          {"dry_run", boolean("Only say what would be taken.")}},
                         {"folder"}),
                  Changes, [](const QJsonObject &arguments) {
                      QStringList words{u"device"_s, u"take"_s, arguments.value("folder"_L1).toString()};
                      if (arguments.value("dry_run"_L1).toBool())
                          words << u"--dry-run"_s;
                      return command(words);
                  }});

} // namespace
