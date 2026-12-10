<!-- Plugins: https://jellespijker.github.io/omabook/docs/plugins.html -->

# Plugins

`P` opens the plugin manager; `omabook plugins` lists the same. Plugins are sorted by what they do, with a quiet mark for each one’s state: on, off, needing something or broken.

[Picture: The plugin manager: plugins sorted by what they do, with one plugin's details beside the list.]

The plugin manager. (demo library of made-up books)

## Install one

`I` opens *Find plugins*, or run `omabook plugin search` and `omabook plugin add storyteller`. Omabook shows what a plugin asks to be allowed before anything is installed. Plugins installed from GitHub update themselves when the update asks for nothing new, and can be rolled back. A plugin that asks for a permission, or has a panel or a view of its own, stays off until you approve it in the plugin manager or with `omabook plugin enable <name> --yes`. An agent can’t approve one. The [plugins page](../plugins.html) lists what is available.

## Storyteller

Writes you a book. Say what you are in the mood for: it builds a world, invents the people, plans a plot with twists seeded before they pay off, and writes chapter one. The next is written while you read the one before. Everything it writes is original by rule. It is also a worked example of a plugin. See [Storyteller](storyteller.html).

## Notebooks

Notebooks of pages on paper: lined, squared, dotted, music staves or Cornell. Write with a pen, type, add pictures and recordings. Handwriting is read, recordings are transcribed, and a page links to the passage you were reading. Export as PDF or Markdown. Notebooks are private books: they stay in your own collections and on your own computers unless you let one go. See [Notebooks](notebooks.html).

## Barbarian Units

Marks old and imperial measures in the book you are reading and shows them in metric in a tooltip: *a hundred feet* shows *about 30 metres*. Idioms, money and names are left alone, the text is never changed, and it asks for no permissions. It needs Omabook 0.8.0. See [Barbarian Units](barbarian-units.html).

## Write your own

`N` in the plugin manager starts one from a template. A source of book details is a folder with a `plugin.json` and a program in any language; Storyteller is a worked example of a full script plugin.

A plugin can mark words in the book you are reading and say something of them, as Barbarian Units does (`Shift+U` hides the marks); read and draw a PDF’s pages; ask which language Omabook speaks; and, as an importer, put a new version of a book’s file in place of the one that came in, as Calibre’s file type plugins do.

Try it on a throwaway library of made-up books, and give it examples that must pass:

```
omabook plugin check my-plugin
omabook plugin run my-plugin --scratch
omabook plugin test my-plugin
```
