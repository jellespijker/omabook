#include "mcp.h"

// The tools of `omabook graph lookup` (#442): each names the command, which
// does the work and prints JSON.

namespace {

using namespace Mcp;
using namespace Qt::StringLiterals;

// NOLINTNEXTLINE(bugprone-throwing-static-initialization): the tool registry is filled at start-up (mcp.h), as mcpcommands.cpp fills it.
const bool registered = [] {
    registerTool({"reference_waiting", "What a reference work waits on the user's word for",
                  "The things of the graph, as far as the user has read, that a reference work (a plugin such as a fan wiki) found "
                  "several pages of and couldn't tell apart: under \"waiting\" each \"thing\" (its number), its \"name\", the "
                  "\"work\" and the \"candidates\" ({id, title}). Nothing of such a page is placed until the user says which it "
                  "is: ask them, then call reference_choose. Never choose for them.",
                  schema(), ReadOnly, [](const QJsonObject &) { return command({u"graph"_s, u"lookup"_s}); }});
    registerTool({"reference_choose", "Say which page a thing is",
                  "The user's word on a thing reference_waiting lists: the page it is, by a candidate's \"id\", whose claims are "
                  "then placed at the chapters they cite (each told only once read that far); or \"refuse\" true, that it is none "
                  "of them. Answers the \"placed\" claims, or \"refused\". Only on the user's own word.",
                  schema({{"thing", integer("The thing's number, as reference_waiting gives it.", 1)},
                          {"id", string("The id of the candidate page the user chose.")},
                          {"refuse", boolean("The user said the thing is none of the pages.")},
                          {"work", string("The reference work, where two wait on the thing.")}},
                         {"thing"}),
                  Changes,
                  [](const QJsonObject &arguments) {
                      QStringList asked{u"graph"_s, u"lookup"_s, QString::number(arguments.value("thing").toInteger())};
                      if (arguments.value("refuse").toBool())
                          asked << u"--refuse"_s;
                      else if (const QString id = arguments.value("id").toString(); !id.isEmpty())
                          asked << u"--pick"_s << id;
                      else
                          return Result::fail(u"Give the \"id\" of the page the user chose, or \"refuse\" true."_s);
                      if (const QString work = arguments.value("work").toString(); !work.isEmpty())
                          asked << u"--work"_s << work;
                      return command(asked);
                  },
                  // A chosen page is read again from the reference work's host.
                  true});
    return true;
}();

} // namespace
