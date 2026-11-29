// The part of the plugin guide (scriptapi.cpp) on trying a plugin out: running
// one thing of it, on a throwaway library (#315), and its examples (#314).

#include "scriptapi.h"

namespace ScriptApi {

QString testingGuide() {
    return QStringLiteral(R"guide(A plugin that asks for any permission, or has QML files of its own (which
asks for `interface`), written into the folder or asking for one more than
before, **stays off until the person approves it**: in the plugin manager,
which lists what it asks for, or with `omabook plugin enable <name> --yes`.
Over MCP nothing approves it, and an agent doesn't say `--yes` for the person:
ask them. Writing any file of a plugin with `plugin_write` takes the approval
of its `interface` away again. Until then `check` and `test` run it on a
throwaway library, as `run --scratch` does. One that asks for nothing and has
no QML runs at once.

`plugin run <name> <what> [json]` runs one thing and prints what it answered,
waiting for a promise: a top-level function (the JSON is its list of
arguments), `metadata:<source>` (a book), `command:<id>` (a context),
`catalog:<format>` (nothing: the library's books), `importer:<name>` (a
book), `format:<name>` (the path of a book, as a JSON string), or
`event:<name>` (the payload). It ends when that one thing has answered:
a timer the script set, or a request it started and didn't return, is not
waited for (hand it to `omabook.wait` if it should be). It waits ten
minutes at most, or `--wait <minutes>`; a command's plugin ends with the
command, so what was unfinished then is dropped and what was already kept
(settings, `data/` files, books) stays. `--library <folder>` points it at
another library (`--create` starts a new one there), and `--folder <folder>` at plugins kept somewhere else
than `~/.config/omabook/plugins`: the plugin's own book formats are
registered for the run either way. The same are MCP tools (`omabook mcp`): `plugin_api`,
`plugin_list`, `plugin_write`, `plugin_check`, `plugin_run`, `plugin_test`, `plugin_enable`.

### Examples: a plugin is not done without them

A plugin that loads may still do the wrong thing, or nothing. **It is not
done until its `tests.json` holds examples that pass**: positive ones (what it
should change, find or make) and negative ones (input it must leave alone, as
it is, and input that is nearly right). `tests.json` lies beside plugin.json
and is a list of cases:

```json
[
    {"name": "feet become metres", "run": "convert", "arguments": ["a 5 ft pole"], "expect": "a 1.52 m pole"},
    {"name": "a word ending in ft is left alone", "run": "convert", "arguments": ["a raft"], "expect": "a raft"},
    {"name": "a command with nothing to do", "run": "command:convert", "arguments": {"book": 3}, "expect": null}
]
```

`run` and `arguments` are what `plugin run` takes (`arguments` may be left out),
and `expect` is the whole answer, compared as JSON: every key and item, numbers
by their value (round them in the script), `null` for a script that returns
nothing. A case fails when the answer differs, when the script throws and when
`run` names nothing. Each name is used once; no other keys are taken.

`omabook plugin test <name>` (the MCP tool `plugin_test`) runs every case, each
in a throwaway place of its own, says each failure with what was expected and
what came back, and exits 1 when any fails (`--json` for all of it). So after
every edit: `plugin check`, then `plugin test`.

### Trying it without touching anything

A **scratch run** is a throwaway library of three made-up books (ids 1 and 2
are Markdown, "The Lighthouse Keeper's Ledger" by Mara Quill and "A Field
Guide to Paper Birds" by Tobias Fern; id 3 is a paper book with no file,
"Notes from the Salt Road" by Ines Calder), a copy of the plugin whose `data/`
folder and settings are empty, Omabook's settings at their defaults, and
silence from the microphone. In it `omabook.ai` has nothing to ask,
`omabook.run` is refused (a program could write anywhere), a file that is on
another computer isn't fetched, and other plugins' book formats are not there.
`omabook.http` does reach the network. All of it is gone after the run.
`plugin test` always runs so; `plugin run --scratch` and `plugin check
--scratch` do on the command line. The MCP tools `plugin_run`, `plugin_check`,
`plugin_write` and `plugin_test` run so by themselves; ask `plugin_run` for
`real_library` only when the person asked for that.
)guide");
}

} // namespace ScriptApi
