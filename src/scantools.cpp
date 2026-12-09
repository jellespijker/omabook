#include "mcp.h"

// The tools of a scan (#382): each names the command (scancommands), which
// does the work and prints JSON.

namespace {

using namespace Mcp;
using namespace Qt::StringLiterals;

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered = [] {
    const QString finding =
        u"Each of \"findings\" is one barcode seen: the \"photo\" it was seen in and its \"region\" there (x, y, width "
        "and height, all in the photo's width), what was \"read\" (the \"isbn\", 13 digits) and its \"state\": "
        "\"added\" with the paper \"copy\" it made, the \"book\" that is a copy of and its \"title\"; \"seen\": a "
        "\"copy\" the library had, which stands in the photo's spot; \"same\": the same copy as the finding \"same\" "
        "names, seen in another photo of the spot too; \"waiting\" with \"why\" (\"unknown\": no catalog that is on knows "
        "it; \"not_looked_up\": none could be asked; \"several\": the catalogs know several books by the title typed of it; "
        "\"moved\": the book's paper \"copy\" stands elsewhere, at \"spot_path\", and the user is to say whether it moved "
        "here or this is a second copy: scan_finding_answer); or \"dismissed\". What waits is settled with "
        "scan_finding_correct, scan_finding_answer and scan_finding_dismiss. "_s;
    registerTool({"scan_start", "Scan photos of barcodes into paper copies",
                  "Reads photos of books' back covers for their barcodes and adds what it finds as books the user has on paper. Each "
                  "ISBN read is looked up with every metadata plugin that is on; one a catalog knows becomes a paper copy, of the "
                  "book when the library has it already (none of its details change), else of a new book in no collection; any other "
                  "waits. Barcodes that are no book's are passed over. The photos are kept with the scan, made smaller and without "
                  "what the camera wrote in them (where they were taken). With \"spot\" (or \"spots\", one for each photo) a "
                  "photo shows that spot, and the copies it adds stand there; scanning a spot again is safe: a book with a copy "
                  "there gains none (that copy gains the ISBN read when it had none, and one that stood in no spot stands there), the "
                  "same book twice in one photo is two copies, overlapping photos of one spot count each copy once, and a book whose "
                  "copies stand elsewhere waits as \"moved\". Answers the scan: its \"id\", whether it is \"open\" (a finding "
                  "still waits), its \"photos\" (each with the \"spot_path\" it shows), its \"findings\", and for a scan into a "
                  "spot \"not_seen\": the paper copies standing there that it did not see, each with its \"title\", which are left "
                  "where they are (lent out, or behind another book). "
                      + finding,
                  schema({{"photos", list("The photos, each a picture file (JPEG, PNG) as an absolute path.", string("A picture file."))},
                          {"spot", string("The spot every photo shows, as spots_list names it: its path (\"Study > Left cabinet\"), or "
                                          "the end of one. spot_add makes one.")},
                          {"spots", list("The spot each photo shows, in the photos' order; an empty one for a photo of no spot.",
                                         string("A spot's path."))}},
                         {"photos"}),
                  Changes, [](const QJsonObject &arguments) {
                      QStringList words = QStringList{u"scan"_s, u"start"_s} + arguments.value("photos").toVariant().toStringList();
                      if (arguments.contains("spot"_L1))
                          words << u"--spot"_s << arguments.value("spot"_L1).toString();
                      for (const auto &spot : arguments.value("spots"_L1).toArray())
                          words << u"--spot"_s << spot.toString();
                      return command(words);
                  }});
    registerTool({"scans_list", "List the scans",
                  "The scans there are, the first started first: each with its \"id\", when it was \"started\" (seconds since 1970), "
                  "whether it is \"open\", and how many \"photos\" and \"findings\" it has, of which how many were \"added\" and how "
                  "many are \"waiting\", \"dismissed\", \"seen\" there already or the \"same\" as another. A scan stays open, on any later "
                  "day too, until nothing of it waits. "
                  "scan_show has a scan's findings.",
                  schema(), ReadOnly, [](const QJsonObject &) { return command({u"scan"_s, u"list"_s}); }});
    registerTool({"scan_show", "Show a scan and its findings",
                  "A scan as scan_start answered it and as it is now: its \"photos\" (each kept as a \"file\", with its \"width\" and "
                  "\"height\" in pixels), its \"findings\" and the \"books\" that came from it (each a \"book\", its \"title\" and "
                  "the paper \"copies\" the scan made of it that are still there). "
                      + finding,
                  schema({{"scan", integer("The scan's number, as scans_list gives it.", 1)}}, {"scan"}), ReadOnly,
                  [](const QJsonObject &arguments) {
                      return command({u"scan"_s, u"show"_s, QString::number(arguments.value("scan").toInteger())});
                  }});
    return true;
}();

} // namespace
