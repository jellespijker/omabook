#pragma once

#include <QJsonObject>
#include <QString>

#include "formatprovider.h"

// A book as a script plugin's format answers it from `open`, made into what
// the Formats layer takes (BookDescription): its details, with authors given
// as one string split and a year given as a number made text, and each
// chapter as HTML, whichever the script found easiest to give: HTML as it is,
// Markdown and plain text made into HTML here. Whether the book is any good
// (it has chapters at all) is the plugin's to say.
namespace ScriptChapters {

[[nodiscard]] BookDescription described(const QJsonObject &book);
// Markdown as HTML, as a chapter given in Markdown is; and for
// `omabook.text.markdownToHtml`.
[[nodiscard]] QString htmlFromMarkdown(const QString &markdown);

} // namespace ScriptChapters
