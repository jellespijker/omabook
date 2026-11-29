#include "manual.h"

// The help's page on crash reports (#18). Out of helptopics.cpp, which has the
// other pages; the same rules hold ({commands} as keys, `backticks` typed).

Manual::Topic Manual::reportTopic() {
    return {
        "reports",
        tr("Reports"),
        tr("What Omabook sends when it starts and when it breaks, what it never sends, and how to say no."),
        {
            {tr("Only some builds"),
             tr("A report needs an address to go to, which a build gets when it is made. A build without one, "
                "such as one you made yourself, sends nothing at all: the settings ({global.settings}) and `omabook "
                "reports` say which yours is.")},
            {tr("On unless turned off"),
             tr("Where reports can be sent they are on. You are told first, by a note in the window or once by a command "
                "in a terminal, and the run that tells you sends nothing, so you can turn them off before anything "
                "leaves. Until someone was told, nothing is sent.")},
            {tr("Each start is reported"),
             tr("Not only faults: each run of the window and of the MCP server is reported, and of the commands at most "
                "one a day for each release. This shows how many people use Omabook and how soon a release reaches them. "
                "It holds the release, release or dev, when the run started, how long it lasted, whether it ended well, "
                "crashed or logged an error, and the random id of this install. Nothing about what you did: no command, "
                "no library size, no content.")},
            {tr("When one is sent"), tr("A crash of the window, a command or the MCP server is sent at the next start. A serious error the "
                                        "program logs is sent as it happens or at the next start. The same fault is sent once a day at "
                                        "most, and only a few reports in all. A start that can't be sent waits at most five days. The "
                                        "hub sends none.")},
            {tr("What a crash report holds"),
             tr("The versions of Omabook, of the system and of Qt; where on the stack it crashed; the part of "
                "Omabook, and its message with only its own technical words left in; what its log said just "
                "before, treated the same; a plugin's name when it is one of the registry's; and a random id of "
                "this install, which names nobody. Reports go to Sentry, in the EU, which is set to keep no "
                "address of yours and no place it would work out from one.")},
            {tr("What is never sent"), tr("A book's text, titles, authors or file names; your notes, highlights and questions; what the AI "
                                          "was asked or answered; the graph; plugins' data and their messages; your name, your computer's, "
                                          "paths, network addresses, e-mail addresses, keys, tokens or reading-site accounts. A word that "
                                          "isn't one of the program's own is left out of every message.")},
            {tr("Turning them off"),
             tr("Switch them off in the settings ({global.settings}), with `omabook reports off`, or with "
                "`\"reports\": false` in config.json. OMABOOK_NO_REPORTS=1 and DO_NOT_TRACK=1 in the environment "
                "do the same. Off means nothing of the reporting runs: no start is counted and no id is sent, and what "
                "waited to be sent is thrown away.")},
            {tr("Seeing what was sent"),
             tr("Show the Last Report in the settings, or `omabook reports --show-last`, shows exactly what the "
                "last one held. Reset the Install ID, or `omabook reports --reset-id`, gives this install a new "
                "id.")},
        }};
}
