#pragma once
// KOReader's sidecars and other Lua data for devicetake_tests (#422), kept
// out of the suite's own file: moc reads that one, and loses its way in
// raw strings full of Lua's quotes and braces.

#include <QByteArray>
#include <QString>

using namespace Qt::StringLiterals;

namespace KoreaderSamples {

// A sidecar as KOReader 2024.04 and later writes it: a highlight, one with a
// note, and a bookmark, in the second and third chapters.
[[nodiscard]] inline QByteArray sidecarOf(const QString &document, const QString &title, double percent, bool finished,
                                          const QString &authors = u"Ann Author"_s) {
    return (uR"(-- we can read Lua syntax here!
return {
    ["annotations"] = {
        [1] = {
            ["chapter"] = "Two",
            ["color"] = "yellow",
            ["datetime"] = "2026-11-02 21:14:05",
            ["drawer"] = "lighten",
            ["page"] = "/body/DocFragment[2]/body/p[1]/text().4",
            ["pos0"] = "/body/DocFragment[2]/body/p[1]/text().4",
            ["pos1"] = "/body/DocFragment[2]/body/p[1]/text().30",
            ["text"] = "lantern swung over the quay",
        },
        [2] = {
            ["color"] = "blue",
            ["datetime"] = "2026-11-03 07:01:00",
            ["note"] = "Her first lie.\nOr is it?",
            ["pos0"] = "/body/DocFragment[3]/body/p[1]/text().0",
            ["pos1"] = "/body/DocFragment[3]/body/p[1]/text().20",
            ["page"] = "/body/DocFragment[3]/body/p[1]/text().0",
            ["text"] = "said she had \"never\" been",
        },
        [3] = {
            ["chapter"] = "Three",
            ["datetime"] = "2026-11-03 07:30:00",
            ["page"] = "/body/DocFragment[3]/body/p[2]/text().0",
        },
    },
    ["doc_props"] = {
        ["authors"] = "%5",
        ["title"] = "%2",
    },
    ["last_xpointer"] = "/body/DocFragment[3]/body/p[2]/text().0",
    ["partial_md5_checksum"] = "%1",
    ["percent_finished"] = %3,
    ["summary"] = {
        ["status"] = "%4",
    },
}
)"_s)
        .arg(document, title, QString::number(percent), finished ? u"complete"_s : u"reading"_s, authors)
        .toUtf8();
}

// The tables KOReader kept before its annotations list: highlights by page, and bookmarks beside them.
inline constexpr const char *older = R"(return {
            ["highlight"] = { [12] = { [1] = { ["datetime"] = "2023-01-01 10:00:00", ["pos0"] = "/body/DocFragment[4]/body/p[1]/text().0",
                                               ["text"] = "an old highlight" } } },
            ["bookmarks"] = { [1] = { ["datetime"] = "2023-01-01 10:00:00", ["highlighted"] = true, ["page"] = "x" },
                              [2] = { ["datetime"] = "2023-01-02 10:00:00", ["notes"] = "Chapter 5", ["page"] = "/body/DocFragment[5]/body" } },
            ["percent_finished"] = 0.2 })";

// Lua data of every kind a sidecar holds, and a few it may.
inline constexpr const char *table = R"(--[[ a long
comment ]] return { ["a"] = "x\"y\\z\n\65\x42", b = -1.5, [3] = true, ["list"] = { "one", 'two', [[three]] },
            ["deep"] = { ["n"] = 12, ["gone"] = nil }, last = false; })";

// UTF-8 written as bytes, as KOReader escapes it.
inline constexpr const char *utf8 = R"(return { ["t"] = "caf\195\169" })";

} // namespace KoreaderSamples
