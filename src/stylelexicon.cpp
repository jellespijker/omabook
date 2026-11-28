#include "stylelexicon.h"

#include <QHash>

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] StyleLexicon::Words german() {
    return {.first = {u"ich"_s, u"mich"_s, u"mir"_s, u"mein"_s, u"meine"_s, u"meinen"_s, u"meinem"_s, u"meiner"_s, u"wir"_s, u"uns"_s,
                      u"unser"_s, u"unsere"_s},
            .second = {u"du"_s, u"dich"_s, u"dir"_s, u"dein"_s, u"deine"_s, u"ihr"_s, u"euch"_s, u"euer"_s},
            .third = {u"er"_s, u"ihn"_s, u"ihm"_s, u"sein"_s, u"seine"_s, u"seinen"_s, u"seinem"_s, u"seiner"_s, u"sie"_s, u"ihre"_s,
                      u"ihren"_s, u"ihrem"_s, u"ihrer"_s},
            .past = {u"war"_s, u"waren"_s,  u"hatte"_s,   u"hatten"_s, u"sagte"_s,  u"sagten"_s, u"ging"_s,   u"gingen"_s,
                     u"kam"_s, u"kamen"_s,  u"sah"_s,     u"sahen"_s,  u"wusste"_s, u"dachte"_s, u"fühlte"_s, u"stand"_s,
                     u"saß"_s, u"fragte"_s, u"blickte"_s, u"begann"_s, u"blieb"_s,  u"lief"_s,   u"wurde"_s,  u"wurden"_s},
            .present = {u"ist"_s,    u"sind"_s,    u"bin"_s,    u"bist"_s,  u"hat"_s,   u"haben"_s, u"sagt"_s,  u"geht"_s,
                        u"kommt"_s,  u"sieht"_s,   u"weiß"_s,   u"denkt"_s, u"fühlt"_s, u"steht"_s, u"sitzt"_s, u"fragt"_s,
                        u"blickt"_s, u"beginnt"_s, u"bleibt"_s, u"läuft"_s, u"wird"_s,  u"werden"_s},
            .inner = {u"dachte"_s,    u"denkt"_s,    u"fühlte"_s,  u"fühlt"_s,  u"wusste"_s,    u"weiß"_s,     u"fragte"_s,
                      u"erinnerte"_s, u"erinnert"_s, u"hoffte"_s,  u"hofft"_s,  u"fürchtete"_s, u"fürchtet"_s, u"begriff"_s,
                      u"begreift"_s,  u"wünschte"_s, u"glaubte"_s, u"glaubt"_s, u"merkte"_s,    u"merkt"_s},
            .everyday = {u"der"_s, u"die"_s, u"das"_s, u"und"_s, u"ist"_s, u"nicht"_s, u"ein"_s, u"eine"_s, u"zu"_s, u"den"_s, u"mit"_s,
                         u"er"_s, u"sie"_s, u"ich"_s, u"auf"_s, u"dem"_s, u"aber"_s, u"als"_s},
            .pastEndsInEd = false};
}

[[nodiscard]] StyleLexicon::Words english() {
    return {.first = {u"i"_s, u"me"_s, u"my"_s, u"mine"_s, u"myself"_s, u"we"_s, u"us"_s, u"our"_s, u"ours"_s, u"ourselves"_s},
            .second = {u"you"_s, u"your"_s, u"yours"_s, u"yourself"_s, u"yourselves"_s},
            .third = {u"he"_s, u"him"_s, u"his"_s, u"himself"_s, u"she"_s, u"her"_s, u"hers"_s, u"herself"_s, u"they"_s, u"them"_s,
                      u"their"_s, u"theirs"_s, u"themselves"_s},
            .past = {u"was"_s,  u"were"_s,    u"had"_s,  u"did"_s,    u"said"_s,  u"went"_s,  u"came"_s,  u"saw"_s,
                     u"knew"_s, u"thought"_s, u"felt"_s, u"got"_s,    u"made"_s,  u"took"_s,  u"stood"_s, u"sat"_s,
                     u"told"_s, u"found"_s,   u"gave"_s, u"looked"_s, u"asked"_s, u"began"_s, u"left"_s,  u"heard"_s},
            .present = {u"is"_s,    u"are"_s,    u"am"_s,    u"has"_s,  u"does"_s,   u"says"_s,   u"goes"_s,   u"comes"_s, u"sees"_s,
                        u"knows"_s, u"thinks"_s, u"feels"_s, u"gets"_s, u"makes"_s,  u"takes"_s,  u"stands"_s, u"sits"_s,  u"tells"_s,
                        u"finds"_s, u"gives"_s,  u"looks"_s, u"asks"_s, u"begins"_s, u"leaves"_s, u"hears"_s},
            .inner = {u"thought"_s,  u"thinks"_s,     u"felt"_s,      u"feels"_s,    u"knew"_s,    u"knows"_s,  u"wondered"_s,
                      u"wonders"_s,  u"remembered"_s, u"remembers"_s, u"hoped"_s,    u"hopes"_s,   u"feared"_s, u"fears"_s,
                      u"realised"_s, u"realises"_s,   u"realized"_s,  u"realizes"_s, u"wished"_s,  u"wishes"_s, u"believed"_s,
                      u"believes"_s, u"noticed"_s,    u"notices"_s,   u"supposed"_s, u"supposes"_s},
            .everyday = {u"the"_s, u"and"_s, u"of"_s, u"to"_s,  u"a"_s,    u"in"_s,  u"was"_s, u"that"_s, u"it"_s,  u"is"_s,
                         u"his"_s, u"her"_s, u"he"_s, u"she"_s, u"with"_s, u"for"_s, u"as"_s,  u"had"_s,  u"but"_s, u"not"_s},
            .pastEndsInEd = true};
}

[[nodiscard]] StyleLexicon::Words spanish() {
    return {.first = {u"yo"_s, u"me"_s, u"mí"_s, u"mi"_s, u"mis"_s, u"nosotros"_s, u"nosotras"_s, u"nos"_s, u"nuestro"_s, u"nuestra"_s},
            .second = {u"tú"_s, u"te"_s, u"ti"_s, u"tu"_s, u"tus"_s, u"vosotros"_s, u"vosotras"_s, u"os"_s, u"usted"_s, u"ustedes"_s},
            .third = {u"él"_s, u"ella"_s, u"ellos"_s, u"ellas"_s, u"le"_s, u"les"_s, u"su"_s, u"sus"_s, u"suyo"_s, u"suya"_s},
            .past = {u"era"_s,    u"eran"_s,     u"estaba"_s, u"estaban"_s, u"había"_s, u"habían"_s, u"dijo"_s,    u"dijeron"_s,
                     u"fue"_s,    u"fueron"_s,   u"iba"_s,    u"vio"_s,     u"sabía"_s, u"pensó"_s,  u"pensaba"_s, u"sintió"_s,
                     u"sentía"_s, u"preguntó"_s, u"miró"_s,   u"quedó"_s,   u"tenía"_s, u"hizo"_s},
            .present = {u"es"_s,   u"son"_s,   u"está"_s,  u"están"_s, u"hay"_s,    u"dice"_s,   u"dicen"_s,
                        u"va"_s,   u"viene"_s, u"ve"_s,    u"sabe"_s,  u"piensa"_s, u"siente"_s, u"pregunta"_s,
                        u"mira"_s, u"queda"_s, u"tiene"_s, u"hace"_s,  u"puede"_s,  u"quiere"_s},
            .inner = {u"pensó"_s, u"pensaba"_s, u"piensa"_s, u"sintió"_s, u"sentía"_s, u"siente"_s, u"sabía"_s, u"sabe"_s, u"preguntaba"_s,
                      u"recordó"_s, u"recordaba"_s, u"esperaba"_s, u"temía"_s, u"teme"_s, u"comprendió"_s, u"comprendía"_s, u"creía"_s,
                      u"cree"_s, u"notó"_s},
            .everyday = {u"el"_s, u"la"_s, u"los"_s, u"las"_s, u"un"_s, u"una"_s, u"y"_s, u"de"_s, u"que"_s, u"en"_s, u"es"_s, u"no"_s,
                         u"se"_s, u"por"_s, u"con"_s, u"para"_s, u"pero"_s, u"como"_s},
            .pastEndsInEd = false};
}

[[nodiscard]] StyleLexicon::Words french() {
    return {.first = {u"je"_s, u"j"_s, u"me"_s, u"moi"_s, u"mon"_s, u"ma"_s, u"mes"_s, u"nous"_s, u"notre"_s, u"nos"_s},
            .second = {u"tu"_s, u"te"_s, u"toi"_s, u"ton"_s, u"ta"_s, u"tes"_s, u"vous"_s, u"votre"_s, u"vos"_s},
            .third = {u"il"_s, u"elle"_s, u"lui"_s, u"son"_s, u"sa"_s, u"ses"_s, u"ils"_s, u"elles"_s, u"leur"_s, u"leurs"_s, u"eux"_s},
            .past = {u"était"_s,   u"étaient"_s, u"avait"_s,  u"avaient"_s, u"dit"_s,     u"disait"_s, u"alla"_s,    u"allait"_s,
                     u"vint"_s,    u"venait"_s,  u"vit"_s,    u"voyait"_s,  u"savait"_s,  u"pensa"_s,  u"pensait"_s, u"sentit"_s,
                     u"sentait"_s, u"fut"_s,     u"furent"_s, u"demanda"_s, u"regarda"_s, u"resta"_s},
            .present = {u"est"_s, u"sont"_s, u"a"_s, u"ont"_s, u"dit"_s, u"va"_s, u"vient"_s, u"voit"_s, u"sait"_s, u"pense"_s, u"sent"_s,
                        u"demande"_s, u"regarde"_s, u"reste"_s, u"fait"_s, u"peut"_s, u"veut"_s},
            .inner = {u"pensa"_s,  u"pensait"_s,   u"pense"_s,      u"sentit"_s,    u"sentait"_s,  u"sent"_s,    u"savait"_s,
                      u"sait"_s,   u"demandait"_s, u"rappela"_s,    u"rappelait"_s, u"espérait"_s, u"espère"_s,  u"craignait"_s,
                      u"craint"_s, u"comprit"_s,   u"comprenait"_s, u"croyait"_s,   u"croit"_s,    u"remarqua"_s},
            .everyday = {u"le"_s, u"la"_s, u"les"_s, u"un"_s, u"une"_s, u"et"_s, u"de"_s, u"des"_s, u"que"_s, u"qui"_s, u"est"_s, u"dans"_s,
                         u"il"_s, u"elle"_s, u"pas"_s, u"ne"_s, u"pour"_s, u"mais"_s},
            .pastEndsInEd = false};
}

[[nodiscard]] StyleLexicon::Words dutch() {
    return {.first = {u"ik"_s, u"mij"_s, u"me"_s, u"mijn"_s, u"wij"_s, u"we"_s, u"ons"_s, u"onze"_s},
            .second = {u"je"_s, u"jij"_s, u"jou"_s, u"jouw"_s, u"jullie"_s, u"u"_s, u"uw"_s},
            .third = {u"hij"_s, u"hem"_s, u"zijn"_s, u"haar"_s, u"zij"_s, u"ze"_s, u"hun"_s, u"hen"_s},
            .past = {u"was"_s,    u"waren"_s, u"had"_s,   u"hadden"_s, u"zei"_s,    u"zeiden"_s, u"ging"_s,    u"gingen"_s, u"kwam"_s,
                     u"kwamen"_s, u"zag"_s,   u"zagen"_s, u"wist"_s,   u"wisten"_s, u"dacht"_s,  u"dachten"_s, u"voelde"_s, u"voelden"_s,
                     u"stond"_s,  u"zat"_s,   u"vroeg"_s, u"keek"_s,   u"begon"_s,  u"bleef"_s,  u"liep"_s},
            .present = {u"is"_s,   u"zijn"_s,   u"ben"_s,   u"bent"_s,   u"heeft"_s,  u"hebben"_s, u"zegt"_s,
                        u"gaat"_s, u"komt"_s,   u"ziet"_s,  u"weet"_s,   u"denkt"_s,  u"voelt"_s,  u"staat"_s,
                        u"zit"_s,  u"vraagt"_s, u"kijkt"_s, u"begint"_s, u"blijft"_s, u"loopt"_s},
            .inner = {u"dacht"_s,      u"denkt"_s,     u"voelde"_s,   u"voelt"_s,   u"wist"_s,    u"weet"_s,   u"vroeg"_s,
                      u"herinnerde"_s, u"herinnert"_s, u"hoopte"_s,   u"hoopt"_s,   u"vreesde"_s, u"vreest"_s, u"besefte"_s,
                      u"beseft"_s,     u"wenste"_s,    u"geloofde"_s, u"gelooft"_s, u"merkte"_s,  u"merkt"_s},
            .everyday = {u"de"_s, u"het"_s, u"een"_s, u"en"_s, u"van"_s, u"in"_s, u"dat"_s, u"ik"_s, u"niet"_s, u"is"_s, u"hij"_s, u"zij"_s,
                         u"op"_s, u"te"_s, u"met"_s, u"voor"_s, u"maar"_s, u"als"_s},
            .pastEndsInEd = false};
}

const QHash<QString, StyleLexicon::Words> &lists() {
    static const QHash<QString, StyleLexicon::Words> all{
        {u"de"_s, german()}, {u"en"_s, english()}, {u"es"_s, spanish()}, {u"fr"_s, french()}, {u"nl"_s, dutch()}};
    return all;
}

} // namespace

QStringList StyleLexicon::languages() {
    QStringList codes = lists().keys();
    codes.sort();
    return codes;
}

const StyleLexicon::Words *StyleLexicon::of(QStringView language) {
    const auto found = lists().constFind(language.toString());
    return found == lists().cend() ? nullptr : &*found;
}
