#include "manual.h"

// The help's page on crash reports (#18). Out of helptopics.cpp, which has the
// other pages; the same rules hold ({commands} as keys, `backticks` typed).

Manual::Topic Manual::reportTopic() {
    return {
        "reports",
        tr("Crash reports"),
        tr("What Omabook sends when it breaks, what it never sends, and how to say no."),
        {
            {tr("Only some builds"),
             tr("A report needs an address to go to, which a build gets when it is made. A build without one, "
                "such as one you made yourself, sends nothing at all: the settings ({global.settings}) and `omabook "
                "reports` say which yours is.")},
            {tr("Told first"), tr("Where reports can be sent they are on, but the first window says what they hold and asks: Send "
                                  "Reports or Don't Send. Nothing leaves the computer before you answer, in the window or with "
                                  "`omabook reports on`.")},
            {tr("When one is sent"), tr("A crash of the window, a command or the MCP server is sent at the next start. A serious error the "
                                        "program logs is sent as it happens or at the next start. The same fault is sent once a day at "
                                        "most, and only a few reports in all. The hub sends none.")},
            {tr("What is sent"), tr("The versions of Omabook, of the system and of Qt; where on the stack it crashed; the part of "
                                    "Omabook, and its message with only its own technical words left in; what its log said just "
                                    "before, treated the same; a plugin's name when it is one of the registry's; and a random id of "
                                    "this install, which names nobody. They go to Sentry, in the EU, which is asked to keep no "
                                    "address of yours.")},
            {tr("What is never sent"), tr("A book's text, titles, authors or file names; your notes, highlights and questions; what the AI "
                                          "was asked or answered; the graph; plugins' data and their messages; your name, your computer's, "
                                          "paths, network addresses, e-mail addresses, keys, tokens or reading-site accounts. A word that "
                                          "isn't one of the program's own is left out of every message.")},
            {tr("Turning them off"),
             tr("Switch them off in the settings ({global.settings}), with `omabook reports off`, or with "
                "`\"reports\": false` in config.json. OMABOOK_NO_REPORTS=1 and DO_NOT_TRACK=1 in the environment "
                "do the same. Off means nothing of the reporting runs, and what waited to be sent is thrown away.")},
            {tr("Seeing what was sent"),
             tr("Show the Last Report in the settings, or `omabook reports --show-last`, shows exactly what the "
                "last one held. Reset the Install ID, or `omabook reports --reset-id`, gives this install a new "
                "id.")},
        }};
}
