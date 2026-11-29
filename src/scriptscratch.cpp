#include "scriptscratch.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <utility>

#include "bookadmission.h"
#include "scriptplugins.h"
#include "testaudio.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] std::unexpected<Failure> unmade(const QString &why) { return std::unexpected(Failure(Failure::Code::ScratchUnmade, {why})); }

// Whether a path in a plugin's folder is one the copy takes: not what the
// plugin wrote (data/), nor a checkout's history.
[[nodiscard]] bool taken(const QString &relative) {
    const QString top = relative.section(u'/', 0, 0);
    return top != "data"_L1 && top != ".git"_L1;
}

// The plugin's folder as `to`, without its data/ folder. A link that stays in
// the folder leads to the same file of the copy; one that leads out of it, or
// into data/, is left behind, so that nothing in the copy leads back.
[[nodiscard]] bool copyPlugin(const QString &from, const QString &to) {
    const QString root = QFileInfo(from).canonicalFilePath();
    if (root.isEmpty() || !QDir().mkpath(to))
        return false;
    QDirIterator entries(root, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (entries.hasNext()) {
        const QFileInfo entry = entries.nextFileInfo();
        const QString relative = QDir(root).relativeFilePath(entry.filePath());
        if (!taken(relative))
            continue;
        const QString copy = to + u'/' + relative;
        if (!QDir().mkpath(QFileInfo(copy).absolutePath()))
            return false;
        if (entry.isSymLink()) {
            const QString target = entry.canonicalFilePath();
            if (target.startsWith(root + u'/') && taken(target.mid(root.size() + 1))
                && !QFile::link(QDir(QFileInfo(copy).absolutePath()).relativeFilePath(to + target.mid(root.size())), copy))
                return false;
        } else if (entry.isDir() ? !QDir().mkpath(copy) : entry.isFile() && !QFile::copy(entry.filePath(), copy)) {
            return false;
        }
    }
    return true;
}

struct MadeUp {
    QString file, title, author, series;
    QStringList tags;
    QByteArray text;
};

[[nodiscard]] QList<MadeUp> madeUpBooks() {
    return {{.file = u"lighthouse.md"_s,
             .title = u"The Lighthouse Keeper's Ledger"_s,
             .author = u"Mara Quill"_s,
             .series = u"Harbour Tales"_s,
             .tags = {u"fiction"_s, u"sea"_s},
             .text = "# The first night\n\nIlse Brandt climbed the ninety steps of the lighthouse at Corran Point and lit the "
                     "lamp.\nThe ledger said the last keeper left in 1893, and that the far pier was 12 miles away.\n\n"
                     "# The ledger\n\nOn the second page someone had written: the tide takes what it is owed.\n"},
            {.file = u"birds.md"_s,
             .title = u"A Field Guide to Paper Birds"_s,
             .author = u"Tobias Fern"_s,
             .series = {},
             .tags = {u"nonfiction"_s, u"craft"_s},
             .text = "# Folding\n\nStart with a square of paper, 15 cm on a side. Fold it corner to corner.\n\n"
                     "# The crane\n\nThe crane takes eighteen folds and about 5 minutes.\n"}};
}

// The books of the scratch library: two to read, with a little said of the
// first one's reading, and a paper one with no file.
[[nodiscard]] std::expected<void, Failure> stock(Library &library, const QString &folder) {
    if (!QDir().mkpath(folder))
        return unmade(folder);
    for (const MadeUp &book : madeUpBooks()) {
        QFile file(folder + u'/' + book.file);
        if (!file.open(QIODevice::WriteOnly) || file.write(book.text) != book.text.size() || !file.flush())
            return unmade(folder);
        file.close();
        BookMeta meta;
        meta.title = book.title;
        meta.authors = {book.author};
        meta.series = book.series;
        meta.seriesIndex = book.series.isEmpty() ? 0 : 1;
        meta.tags = book.tags;
        meta.language = u"en"_s;
        if (const Library::Added added = BookAdmission::add(library, file.fileName(), meta); !added.error.isEmpty())
            return unmade(added.error);
    }
    BookMeta paper;
    paper.title = u"Notes from the Salt Road"_s;
    paper.authors = {u"Ines Calder"_s};
    paper.tags = {u"travel"_s};
    if (const Library::Added added = library.addEntry(paper, true); !added.error.isEmpty())
        return unmade(added.error);
    library.setReading(1, u"reading"_s, 4, {});
    library.setNotes(1, u"recap"_s, {.place = {}, .text = u"Ilse has arrived at Corran Point."_s, .updated = 0});
    return {};
}

} // namespace

ScriptScratch::OwnFormatsOnly::OwnFormatsOnly() : m_loader(Formats::setProviderLoader({})) {
    for (const FormatProvider &provider : Formats::providers())
        if (provider.id.startsWith("plugin:"_L1))
            m_aside << provider;
    for (const FormatProvider &provider : std::as_const(m_aside))
        Formats::removeProvider(provider.id);
}

ScriptScratch::OwnFormatsOnly::~OwnFormatsOnly() {
    for (const FormatProvider &provider : std::as_const(m_aside))
        Formats::addProvider(provider);
    Formats::setProviderLoader(std::move(m_loader));
}

std::expected<std::unique_ptr<ScriptScratch>, Failure> ScriptScratch::make(const ScriptTools::Context &asked, const QString &name) {
    std::unique_ptr<ScriptScratch> scratch(new ScriptScratch(asked));
    if (scratch->m_asked.folder.isEmpty())
        scratch->m_asked.folder = ScriptPlugins::defaultFolder();
    return scratch->fill(name).transform([&scratch] { return std::move(scratch); });
}

std::expected<void, Failure> ScriptScratch::fill(const QString &name) {
    const QString plugin = m_asked.folder + u'/' + name;
    if (!ScriptTools::validName(name) || !QFileInfo(plugin).isDir())
        return std::unexpected(Failure(Failure::Code::PluginNotThere, {name, m_asked.folder}));
    if (!m_folder.isValid())
        return unmade(m_folder.errorString());
    if (!copyPlugin(plugin, m_folder.filePath(u"plugins/"_s) + name))
        return unmade(plugin);
    m_settings = std::make_unique<Settings>(m_folder.filePath(u"config.json"_s));
    const QString root = m_folder.filePath(u"library"_s);
    m_settings->setLibraryPath(root);
    m_library = std::make_unique<Library>(root);
    if (QString why; !m_library->createIfMissing().open(&why))
        return unmade(why);
    if (m_asked.audio == nullptr) {
        const auto silence = TestAudio::microphone(u"silence"_s);
        if (!silence)
            return unmade(u"TestAudio"_s);
        m_silence.emplace(*silence, [] { return TestAudio::speakers(); });
    }
    return stock(*m_library, m_folder.filePath(u"books"_s));
}

ScriptTools::Context ScriptScratch::context() {
    ScriptTools::Context context = m_asked;
    context.folder = m_folder.filePath(u"plugins"_s);
    context.settings = m_settings.get();
    context.library = [library = m_library.get()] { return library; };
    if (m_silence)
        context.audio = &*m_silence;
    context.throwaway = false;
    context.contained = true;
    return context;
}
