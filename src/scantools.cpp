#include "mcp.h"

// The tools of a scan (#382): each names the command (scancommands), which
// does the work and prints JSON.

namespace {

using namespace Mcp;
using namespace Qt::StringLiterals;

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered = [] {
    const QString finding =
        u"Each of \"findings\" is one barcode or spine seen (its \"kind\"): the \"photo\" it was seen in and its "
        "\"region\" there (x, y, width and height, all in the photo's width), what was \"read\" (a barcode's \"isbn\", "
        "13 digits; a spine's \"title\" and \"author\" as printed, empty where none could be read, with \"partly\" when "
        "only part of the title could be) and its \"state\": \"added\" with the paper \"copy\" it made, the \"book\" "
        "that is a copy of and its \"title\", and of a spine \"added_as\": \"read\" (the library's book, or a new one "
        "exactly as printed) or \"catalog\" (a new book that was also given the description, cover and language of the one "
        "work a catalog knows by both its title and author); \"seen\": a "
        "\"copy\" the library had, which stands in the photo's spot; \"same\": the same copy as the finding \"same\" "
        "names, seen in another photo of the spot too; \"waiting\" with \"why\" (\"unknown\": no catalog that is on knows "
        "it; \"not_looked_up\": none could be asked; \"several\": the catalogs know several books by the title typed of it; "
        "\"moved\": the book's paper \"copy\" stands elsewhere, at \"spot_path\", and the user is to say whether it moved "
        "here or this is a second copy: scan_finding_answer; \"unread\": no title could be read off the spine; "
        "\"partly_read\": only part of it); or \"dismissed\". What waits is settled with "
        "scan_finding_correct, scan_finding_answer and scan_finding_dismiss. "_s;
    registerTool(
        {"scan_start", "Scan photos of barcodes or spines into paper copies",
         "Reads photos of books' back covers for their barcodes, or with \"spines\" photos of shelves for the titles on "
         "their spines, and adds what it finds as books the user has on paper. Each "
         "ISBN read is looked up with every metadata plugin that is on; one a catalog knows becomes a paper copy, of the "
         "book when the library has it already (none of its details change), else of a new book in no collection; any other "
         "waits. Barcodes that are no book's are passed over. The photos are kept with the scan, made smaller and without "
         "what the camera wrote in them (where they were taken). A video panned along a cabinet may be given among the "
         "photos: a few sharp frames of it, far enough apart that the shelf moved, are read and kept as its photos, and a "
         "book seen in several of them is counted once. With \"spot\" (or \"spots\", one for each photo or video) a "
         "photo shows that spot, and the copies it adds stand there; scanning a spot again is safe: a book with a copy "
         "there gains none (that copy gains the ISBN read when it had none, and one that stood in no spot stands there), the "
         "same book twice in one photo is two copies, overlapping photos of one spot count each copy once, and a book whose "
         "copies stand elsewhere waits as \"moved\". Answers the scan: its \"id\", whether it is \"open\" (a finding "
         "still waits), its \"photos\" (each with the \"spot_path\" it shows), its \"findings\", and for a scan into a "
         "spot \"not_seen\": the paper copies standing there that it did not see, each with its \"title\", which are left "
         "where they are (lent out, or behind another book). "
             + finding,
         schema({{"photos", list("The photos, each a picture file (JPEG, PNG) or a video (MP4, WebM: read with "
                                 "ffmpeg), as an absolute path.",
                                 string("A picture or video file."))},
                 {"spines", boolean("Read the titles and authors on the books' spines, in place of barcodes, with the model the user "
                                    "chose for seeing pictures (their own AI server unless they allowed a hosted one for it). A "
                                    "title read whole is the library's book of that title and author when it has one, which gains a "
                                    "copy and keeps its details; else a new book exactly as printed, in no collection, which a "
                                    "catalog gives only a description, cover and language, and only when exactly one work it knows "
                                    "agrees with both title and author; never an ISBN, year or publisher. A spine with no title "
                                    "read, or only part of one, waits. The scan's \"shelves\" are those seen, each offered as a "
                                    "spot: scan_shelf_spot makes one.")},
                 {"spot", string("The spot every photo shows, as spots_list names it: its path (\"Study > Left cabinet\"), or "
                                 "the end of one. spot_add makes one.")},
                 {"spots",
                  list("The spot each photo or video shows, in their order; an empty one for one of no spot.", string("A spot's path."))}},
                {"photos"}),
         Changes, [](const QJsonObject &arguments) {
             QStringList words = QStringList{u"scan"_s, u"start"_s} + arguments.value("photos").toVariant().toStringList();
             if (arguments.value("spines"_L1).toBool())
                 words << u"--spines"_s;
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
    registerTool({"scan_shelf_spot", "Make a shelf a scan saw a spot",
                  "A scan of spines offers each shelf it saw in a photo as a spot (scan_show's \"shelves\": each with its "
                  "\"photo\", its number from the top as \"shelf\", its \"region\" and the \"findings\" on it) and makes none "
                  "unasked, since a shelf half in the photo would make a wrong one. This makes one: a spot called \"name\" (else "
                  "\"Shelf\" and its number) inside the spot the photo shows, or at the top for a photo of none, or the spot of "
                  "that name there already; and every paper copy the findings on that shelf made or saw stands in it. Answers "
                  "the \"spot\" and its \"path\".",
                  schema({{"finding", integer("A finding on the shelf, as scan_show lists them.", 1)},
                          {"name", string("The spot's name, such as \"Shelf 2\".")}},
                         {"finding"}),
                  Changes, [](const QJsonObject &arguments) {
                      QStringList words{u"scan"_s, u"shelf"_s, QString::number(arguments.value("finding"_L1).toInteger())};
                      if (arguments.contains("name"_L1))
                          words << u"--name"_s << arguments.value("name"_L1).toString();
                      return command(words);
                  }});
    return true;
}();

} // namespace
