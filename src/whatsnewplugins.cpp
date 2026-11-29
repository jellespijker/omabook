#include "whatsnewplugins.h"

// The 0.8.0 release's entries: words a plugin marks in a book (#313), approval before a plugin gets what it
// asks for (#316), Barbarian Units among the plugins (#319), and reports on unless turned off (#326), which
// only a build with reports has to announce. And the 0.8.1 release's: approval for a plugin's own interface (#331).
QList<Manual::Step> pluginWordsRelease() {
    return {
        {"plugin-words", "0.8.0", Manual::tr("Plugins can mark words"),
         Manual::tr("A plugin can mark words in the book you are reading and say something on them: point at a dotted line, or "
                    "tap it. {reader.plugin_marks} hides the marks or shows them; the book is not changed."),
         "", "reader.plugin_marks", "reader", ""},
        {"plugin-approval", "0.8.0", Manual::tr("Plugins wait for your approval"),
         Manual::tr("A plugin written into the plugin folder that asks for a permission, or for more than you approved, stays "
                    "off until you approve it in {library.plugins}. This guards against mistakes more than against intent."),
         "", "library.plugins", "library", ""},
        {"barbarian-units", "0.8.0", Manual::tr("Old measures, in metric"),
         Manual::tr("The Barbarian Units plugin marks old and imperial measures in the book you are reading and shows them in "
                    "metric: \"a hundred feet\" is about 30 metres. Install it from {library.plugins}."),
         "", "library.plugins", "library", ""},
#ifdef OMABOOK_REPORTS
        {"reports-counted", "0.8.0", Manual::tr("Reports are on unless turned off"),
         Manual::tr("A build that can send reports now has them on unless you turn them off, and counts each run: how long it "
                    "lasted, how it ended and a random install id. You are told first; {global.settings} and `omabook reports "
                    "off` turn them off."),
         "", "global.settings", "", ""},
#endif
        {"plugin-interface", "0.8.1", Manual::tr("Plugin panels need approval too"),
         Manual::tr("A new plugin with a panel or view of its own stays off until you approve its interface in "
                    "{library.plugins}: it can do all the window can. Plugins that already ran keep working."),
         "", "library.plugins", "library", ""},
    };
}
