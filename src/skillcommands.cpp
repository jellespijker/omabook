#include "skillcommands.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <optional>

#include "clioutput.h"
#include "scriptapi.h"

using CliOutput::fail;
using CliOutput::print;

// The skill is laid out as agents' skills are: a short SKILL.md that is
// read every time, and parts in references/ read only when the task needs
// them. The part on writing plugins is made from the table the scripts' own
// `omabook` object is described by, so it says what this build offers.
namespace {

QStringList skillParts() { return {"library", "graph", "plugins"}; }

std::optional<QByteArray> skillPart(const QString &part) {
    if (part == "plugins")
        return QByteArray(
                   "# Writing a plugin\n\nPart of the Omabook skill (`omabook skill plugins`; `omabook plugin api` prints the same).\n")
               + ScriptApi::guide().section('\n', 2).replace("\n### ", "\n## ").toUtf8();
    QFile bundled(part.isEmpty() ? QString(":/skill.md") : ":/skill/" + part + ".md");
    if (!bundled.open(QIODevice::ReadOnly))
        return std::nullopt;
    return bundled.readAll();
}

// The skill, or one of its parts, or all of it.
int printed(const QString &asked, bool all) {
    if (!asked.isEmpty() && !skillParts().contains(asked))
        return fail("There is no part " + asked + " of the skill. Its parts are library, graph and plugins.");
    QStringList parts{QString()};
    if (all)
        parts += skillParts();
    else if (!asked.isEmpty())
        parts = {asked};
    QStringList text;
    for (const QString &part : std::as_const(parts)) {
        const auto contents = skillPart(part);
        if (!contents)
            return fail("The skill is missing from this build.");
        text << QString::fromUtf8(*contents).trimmed();
    }
    print(stdout, text.join("\n\n"));
    return 0;
}

int installed() {
    const QDir home = QDir::home();
    const QString directory = home.filePath(".agents/skills/omabook");
    if (!QDir().mkpath(directory + "/references"))
        return fail("The skill can't be written to " + directory);
    const QStringList written = QStringList{QString()} + skillParts();
    for (const QString &part : written) {
        const auto contents = skillPart(part);
        if (!contents)
            return fail("The skill is missing from this build.");
        QSaveFile target(part.isEmpty() ? directory + "/SKILL.md" : directory + "/references/" + part + ".md");
        if (!target.open(QIODevice::WriteOnly) || target.write(*contents) != contents->size() || !target.commit())
            return fail("The skill can't be written to " + directory);
    }
    // Claude Code looks in its own folder; a link keeps one copy.
    const QString link = home.filePath(".claude/skills/omabook");
    if (!QFileInfo::exists(link) && !QFileInfo(link).isSymLink()
        && (!home.mkpath(".claude/skills") || !QFile::link("../../.agents/skills/omabook", link)))
        return fail("Installed in " + directory + ", but it can't be linked into ~/.claude/skills.");
    print(stdout, "Installed the Omabook skill in " + directory);
    return 0;
}

} // namespace

int runSkillCli(const QStringList &arguments) {
    QCommandLineParser parser;
    parser.setApplicationDescription("Print the agent skill, one part of it (library, graph, plugins), or all of it with --all; "
                                     "install it for your coding agents with: skill install.");
    parser.addHelpOption();
    parser.addOption({"json", "Print the result as JSON."});
    parser.addOption({"library",
                      "Use the library in this folder instead of the current one, for this run only (omabook "
                      "libraries --use changes the one in use; add --create to start a new one there).",
                      "folder"});
    parser.addPositionalArgument("part",
                                 "library, graph or plugins; or install, to copy it to ~/.agents/skills/omabook "
                                 "and link it into ~/.claude/skills.",
                                 "[part|install]");
    parser.addOption({"all", "The skill and every part, one after the other."});
    QStringList rest = arguments;
    rest.removeAt(1);
    rest[0] = "omabook skill";
    parser.process(rest);
    if (parser.positionalArguments().size() > 1) {
        print(stderr, parser.helpText().trimmed());
        return 1;
    }
    const QString asked = parser.positionalArguments().value(0);
    return asked == "install" ? installed() : printed(asked, parser.isSet("all"));
}
