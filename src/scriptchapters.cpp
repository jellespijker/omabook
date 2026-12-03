#include "scriptchapters.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QRegularExpression>
#include <QTextDocument>
#include <algorithm>

namespace {

// Plain text as paragraphs: a blank line parts them, and a line's end is kept.
QString htmlFromText(const QString &text) {
    QString html;
    static const QRegularExpression blank(R"(\n[ \t]*\n)");
    for (const QString &paragraph : QString(text).replace("\r\n", "\n").split(blank, Qt::SkipEmptyParts))
        if (!paragraph.trimmed().isEmpty())
            html += "<p>" + paragraph.trimmed().toHtmlEscaped().replace('\n', "<br>") + "</p>\n";
    return html;
}

// A chapter's words as HTML: whichever the script gave, HTML first.
QString htmlOf(const QJsonObject &chapter) {
    if (chapter.value("html").isString())
        return chapter.value("html").toString();
    if (chapter.value("markdown").isString())
        return ScriptChapters::htmlFromMarkdown(chapter.value("markdown").toString());
    return htmlFromText(chapter.value("text").toString());
}

} // namespace

QString ScriptChapters::htmlFromMarkdown(const QString &markdown) {
    QTextDocument converted;
    converted.setMarkdown(markdown);
    return converted.toHtml();
}

BookDescription ScriptChapters::described(const QJsonObject &book) {
    BookDescription description;
    QJsonObject details = book;
    if (details.value("published").isDouble())
        details.insert("published", QString::number(details.value("published").toInt()));
    if (details.value("authors").isString())
        details.insert("authors", QJsonArray::fromStringList(BookMeta::splitAuthors(details.value("authors").toString())));
    description.meta = BookMeta::fromJson(details);
    description.cover = book.value("cover").toString();
    for (const auto &value : book.value("chapters").toArray()) {
        const QJsonObject chapter = value.toObject();
        description.chapters.append({chapter.value("title").toString().simplified(), htmlOf(chapter), chapter.value("file").toString(),
                                     std::clamp(chapter.value("level").toInt(), 0, 8)});
    }
    return description;
}
