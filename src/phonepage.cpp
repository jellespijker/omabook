#include "phonepage.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>

using namespace Qt::StringLiterals;

namespace {

// What the page says, in the language Omabook is in (bin/i18n reads what tr() is handed).
constexpr auto tr = [](const char *text) { return QCoreApplication::translate("PhonePage", text); };

// Words for the page's own script, which shows them as it goes: as a script's
// object, with nothing in them that could end the script early.
[[nodiscard]] QString scriptWords() {
    const QJsonObject words{{"sending", tr("Sending photo %1 of %2…")},
                            {"refused", tr("A photo was not taken: %1")},
                            {"reading", tr("Reading the photos…")},
                            {"lost", tr("The hub can't be reached. Are you on the same network?")}};
    return QString::fromUtf8(QJsonDocument(words).toJson(QJsonDocument::Compact)).replace(u"<"_s, u"\\u003c"_s);
}

// The look: the phone's own light or dark, and large enough to tap.
constexpr auto style = R"(
:root { color-scheme: light dark; font-family: system-ui, sans-serif; }
body { margin: 0 auto; padding: 1rem; max-width: 36rem; line-height: 1.4; }
h1 { font-size: 1.4rem; }
label, fieldset { display: block; margin: 1rem 0; }
select, button, .take { font: inherit; width: 100%; padding: 0.8rem; box-sizing: border-box; border-radius: 0.5rem; }
.take { display: block; text-align: center; border: 2px solid currentColor; font-weight: 600; }
.take input { display: none; }
fieldset label { margin: 0.4rem 0; }
#standing { font-weight: 600; }
)";

// What it does: each photo sent as it is taken, with the spot chosen; the
// photos read when asked; and how things stand shown while they are read.
constexpr auto script = R"(
const base = document.body.dataset.base;
const said = (text) => { document.getElementById("said").textContent = text; };
const show = (state) => {
  document.getElementById("standing").textContent = state.standing || "";
  if (state.said !== undefined) said(state.said);
  document.getElementById("read").disabled = state.reading || !state.waiting;
  if (state.reading) setTimeout(look, 2000);
};
const look = () => fetch(base + "/state").then((r) => r.json()).then(show).catch(() => said(words.lost));
document.getElementById("photos").addEventListener("change", async (event) => {
  const files = [...event.target.files];
  const spot = document.getElementById("spot").value;
  for (const [index, file] of files.entries()) {
    said(words.sending.replace("%1", index + 1).replace("%2", files.length));
    try {
      const answer = await fetch(base + "/photos?spot=" + encodeURIComponent(spot), { method: "POST", body: file });
      const state = await answer.json();
      if (!answer.ok) { said(words.refused.replace("%1", state.said || answer.status)); return; }
      show(state);
    } catch (e) { said(words.lost); return; }
  }
  said("");
  event.target.value = "";
});
document.getElementById("read").addEventListener("click", async () => {
  const spines = document.querySelector("input[name=kind]:checked").value === "spines" ? "1" : "0";
  said(words.reading);
  try {
    const answer = await fetch(base + "/read?spines=" + spines, { method: "POST" });
    show(await answer.json());
  } catch (e) { said(words.lost); }
});
look();
)";

} // namespace

QByteArray PhonePage::html(const QString &base, const QList<Spot> &spots) {
    QString options = u"<option value=\"\">%1</option>"_s.arg(tr("No spot").toHtmlEscaped());
    for (const Spot &spot : spots)
        options += u"<option value=\"%1\">%2</option>"_s.arg(spot.id.toHtmlEscaped(), spot.path.toHtmlEscaped());
    const QString page =
        u"<!DOCTYPE html>\n<html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
        "<meta name=\"referrer\" content=\"no-referrer\"><title>%1</title><style>%2</style></head>\n"
        "<body data-base=\"%3\"><h1>%1</h1><p>%4</p>"
        "<label>%5 <select id=\"spot\">%6</select></label>"
        "<label class=\"take\">%7<input id=\"photos\" type=\"file\" accept=\"image/*\" capture=\"environment\" multiple></label>"
        "<p id=\"standing\"></p>"
        "<fieldset><legend>%8</legend>"
        "<label><input type=\"radio\" name=\"kind\" value=\"barcodes\" checked> %9</label>"
        "<label><input type=\"radio\" name=\"kind\" value=\"spines\"> %10</label></fieldset>"
        "<button id=\"read\" type=\"button\" disabled>%11</button>"
        "<p id=\"said\" aria-live=\"polite\"></p>"
        "<script>const words = %12;%13</script></body></html>\n"_s.arg(
            tr("Photos for a scan").toHtmlEscaped(), QString::fromLatin1(style), base.toHtmlEscaped(),
            tr("Take photos of the back covers of books, or of a shelf, and Omabook on the hub reads them into a scan. What it "
               "can't read waits for you in Findings to review, in Omabook's window.")
                .toHtmlEscaped(),
            tr("The spot the photos show").toHtmlEscaped(), options, tr("Take photos").toHtmlEscaped(), tr("Read").toHtmlEscaped(),
            tr("Barcodes on the back covers").toHtmlEscaped(), tr("Titles on the spines").toHtmlEscaped(),
            tr("Read the photos").toHtmlEscaped(), scriptWords(), QString::fromLatin1(script));
    return page.toUtf8();
}

QString PhonePage::standing(qsizetype waiting, bool reading) {
    if (reading)
        return tr("Reading the photos…");
    return tr("Photos waiting to be read: %1").arg(waiting);
}

QString PhonePage::outcome(const Outcome &read) {
    return tr("Read %1 photos: %2 books added, %3 copies there already, and %4 waiting for you in Findings to review, in "
              "Omabook's window.")
        .arg(read.photos)
        .arg(read.added)
        .arg(read.seen)
        .arg(read.waiting);
}

QString PhonePage::unread(const QString &why) { return tr("The photos couldn't be read, and still wait: %1").arg(why); }
