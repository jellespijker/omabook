#include "reportwords.h"

#include <QSet>
#include <QStringList>

using namespace Qt::StringLiterals;

namespace {

// In small letters, by the alphabet.
const char *const common = R"(
a able abort aborted about accept accepted access account action active add added adding address after again against agent
all allocate allocation allow allowed allows already also always an and annotation annotations another answer answered
answering answers any anymore app application are argument arguments as ask asked asking assert assertion assign assigned
asynchronous at attempt attempts audio authentication authorization automatic automatically available await away

back background backend backup bad base batch be became because become been before began begin beginning being below beside
best between big binding bindings bit block blocked body book books bool boolean both bound boundary break breaches broken
brought buffer bug build builds built bulk busy but button by byte bytes

cache cached calendar call called caller calls can can't cancel canceled cancelled cannot capability capture carried carry
case catalog cause caused certificate chain change changed changes channel chapter chapters character characters check
checked checking child chosen class clean clear click client clipboard clock clone close closed closes closing code codec
collection collections color column combination command commands commit common compare compared compile compiler complete
completed component computer computers condition config configuration configured conflict connect connected connecting
connection connections console constraint construct construction constructor consumer contain contains content contents
context continue control conversion convert converted converter copied copies copy copying core corrupt corrupted could
couldn't count counted counter counting cover covers crash crashed create created creating creation credential credentials
critical current currently cursor cut cycle

daemon damaged data database date day days dead deadlock deadline debug declared decode decoded decoder decoding decrypt
decrypted default defaults deferred define defined definition delay delete deleted deleting denied dependency deprecated
depth description descriptor destination destroy destroyed destructor detail details detect detected device devices dialog
did didn't different dimension directory disabled disconnect disconnected disk dismissed display divide division do document
does doesn't doing don't done double down download downloaded downloading draw drawn drive driver drop dropped due duplicate
duration during

each early edit edited editor either element else embedded embedding embeddings empty enabled encode encoded encoder
encoding encrypt encrypted encryption end ended ending engine enough enter entry entries enum environment error errors
escape evaluate evaluated even event events ever every exact exactly examine exceed exceeded exceeds except exception
exceptions exchange exclusive execute executed executing execution exist existing exists exit exited expect expected expired
expires export exported expression extension external extra extract extracted

fail failed failing fails failure failures false fatal feature fetch fetched few field fields file files filesystem fill
filter final finalize finally find finding finds fine fingerprint finish finished first fit fix fixed flag flags floating
flush focus folder folders follow followed following font fonts for forbidden force forced foreign forever fork form format
formats found fraction frame frames free fresh from full fully function functions further future

gateway gave general generate generated generator get gets getting give given gives gl global go goes going gone got graph
graphics greater group grow guard

had half handle handled handler handles handshake hang happen happened hardware has hash have having header headers heap
help here hidden hide high highlight highlights history hit hold holds home host hosted hour hours how however hub hubs

i/o id identifier identity idle if ignore ignored ignoring illegal image images immediately implementation implemented
import imported importer importing impossible in incompatible incomplete inconsistent incorrect increase index indexed
indexes indexing individual infinite info information inherit initial initialisation initialise initialised initialization
initialize initialized initializing ink inline inner input insert inserted inserting inside install installed installing
instance instead insufficient int integer integrity interface internal interrupt interrupted interval into invalid invoke
invoked io is isn't issue it item items iterator its itself

job jobs join joined journal just

keep keeping keeps kept kernel key keys keyring kill killed kind kinds knew know knowledge known knows

label lack language large larger last late later latest layer layers layout lazy leak least leave leaving left length less
let letter level library libraries license lie life like limit limited line lines link linked linking links list listed
listen listening little live load loaded loader loading local locale located location lock locked locking log logged logic
login logs long longer look looked looking loop lose lost low lower

machine made magic mail main make makes making malformed manage managed manager manifest manual many map mapped mapping margin
mark marked marks match matched matches matching maximum may maybe me mean meaning means meant media member memory menu
merge merged message messages meta metadata method metric microphone middle might migrate migrated migration milliseconds
mime minimum minute minutes mismatch missed missing mistake mistaken mixed mode model models modified modify module moment
monitor month months more most mount mounted mouse move moved moves moving ms much multiple must mutex

name named names namespace native near nearest necessary need needed needs negative neither nested network never new newer
newest next night nightly no nobody node nodes non none nonexistent nor normal not note notebook notes nothing notice
notification now null number numbers

object objects obsolete obtain occur occurred occurs odd of off offer offered offline offscreen offset often ok old older
omitted on once one ones online only onto open opened opening opens operand operation operations operator option optional
options or order ordered origin original orphan other others otherwise out outcome outdated output outside over overflow
overlap override owned owner ownership

package packet padding page pages paint painter pair paired pairing pane panel panic parallel parameter parameters parent
parse parsed parser parsing part partial partially particular parts pass passage passages passed passing password past patch
path paths pattern pause peer pending per percent perform performed permanent permission permissions person phase phone
phones picker picture pid piece pieces pipe pixel pixels pixmap place placed places plain plan platform play playback player
playing please plugin plugins point pointed pointer points policy pool poor port portal position positive possible possibly
post power prefix prepare prepared present preserve press pressed preview previous primary print printed priority private
privilege probably problem procedure proceed process processed processes processing produce produced producer profile
program progress prompt proper properly property protected protocol provide provided provider providers proxy public publish
published pull purge push put

qualified quality query question queue queued quick quiet quit quota quote quoted

race raise random range rate rather raw re reach reached reaches reaching read reader readers readiness reading reads ready
real really reason rebuild receive received receiver receiving recent recognise recognised recognition recognize recognized
recognizer record recorded recorder recording records recover recovery recursion recursive redirect reduce reference
references referenced refresh refreshed refusal refuse refused refuses refusing region register registered registration
registry regular reject rejected related relation relative release released reload reloaded rely remain remaining remains
remember remote removal remove removed removes removing rename renamed render rendered renderer rendering reopen repair
repaired repeat repeated replace replaced replay replica replication replied reply report reported reporting reports
repository represent request requested requests require required requires reserved reset resize resolution resolve resolved
resource resources respond response rest restart restarted restore restored restoring restrict restriction result results
resume retried retries retry retrying return returned returning returns reuse revision revoked rewrite rich right role
rollback root rotate rotated round row rows rule rules run runner running runs runtime

safe safely said same sample sandbox save saved saves saving say says scale scan scanned scanner scene schedule scheduled
schema scope screen script scripts scroll seal sealed search searched searching second secondary seconds secret section
sections secure security see seek seem seems seen segment segmentation select selected selection self send sender sending
sends sense sensitive sent sentence separate separator sequence serial serialize serious serve served server servers serves
service services serving session sessions set sets setting settings setup severe shader shadow shape share shared sharing
shelf shell short shorter should shouldn't show showed showing shown shows shut shutdown side sides sign signal signature
signed signing silent similar simple since single site sites size sized sizes skip skipped sleep slot slow small smaller
snapshot snapshots so socket software some somehow something sometimes soon sort sorted sound source sources space spaces
spawn speak speaker special specific specified specify speech speed split spoken spread sql ssh stack stale stand standard
standing start started starting starts startup stat state statement static statistics status stay stayed stays step steps
still stop stopped stopping stops storage store stored stores storing story strange stream streaming streams strict string
strings stroke strokes strong struct structure style styles sub subject submit subscribe subscribed subscription success
successful successfully such suffix suitable sum summary supervisor supplied support supported supports suppose supposed
suppressed sure surface suspend suspended switch switched symbol symbolic sync synced synchronization synchronize
synchronous syncing syncs syntax system

tab table tables tag tags take taken takes taking target task tasks tell temporary tenant tenants term terminal terminate
terminated test text texture than that that's the their them theme themes then there therefore these they thing things
think this those though thread threads three through throw thrown thus tile time timed timeline timeout timer times
timestamp tiny title to today together token tokens told tomorrow tone too took tool tools top total touch trace track
tracked trailing transaction transcode transcript transcription transfer transform transient translate translated
translation translator transport trap trash tree tried tries trigger triggered trim true truncate truncated trust trusted
try trying turn turned turns twice two type typed types

udp unable unauthorized unavailable unbalanced uncaught unchanged unchecked unclosed uncompressed undefined under underflow
undo unencrypted unexpected unexpectedly unfinished unhandled unicode uninitialized union unique unit units unix unknown
unless unlink unlinked unload unloaded unlock unlocked unmatched unnamed unpack unpaired unrecognised unrecognized
unreachable unreadable unregister unresolved unsafe unsaved unset unsigned unspecified unsupported untrusted until unused
unusable unusual unwritable up update updated updates updating upgrade upgraded upgrading upload uploaded upon usable usage
use used useful user users uses using utf utility

valid validate validated validation validator value values variable variant vector verification verified verify version
versions very via video view viewer views virtual visible visit voice voices volume

wait waited waiting waits wake walk want wanted wants warn warned warning warnings was wasn't watch watched watcher way ways
we weak wedged week weeks well went were weren't what whatever when whenever where whereas whether which while white who
whole whom whose why wide widget width will window windows with within without won't word words work worked worker working
works world worlds worse would wouldn't wrap wrapped writable write writer writers writes writing written wrong wrote

x yaml year years yes yet you your

zero zip zone zoom
)";

// Written with capitals, and said only so.
const char *const names = R"(
AI Aether Anthropic API ASCII CBR CBZ CLI CPU D-Bus DBus DNS EPUB EOF GPU Gemini Goodreads Hardcover HTML HTTP HTTPS ID IO
IP JSON Kindle KOReader MCP MOBI OAuth OPDS Ollama Omabook Omarchy OpenAI PDF PNG Poppler Qt QML QObject QString QUrl QFile
Quick RangeError ReferenceError SQL SQLite SSH SSL SyntaxError TCP TLS TypeError URL UTF UUID Wayland Whisper X11 XML ZIP
Calibre Cannot Folio Unable
)";

[[nodiscard]] QSet<QString> setOf(const char *words) {
    const QStringList list = QString::fromLatin1(words).simplified().split(u' ');
    return {list.begin(), list.end()};
}

} // namespace

bool ReportWords::known(const QString &word, bool first) {
    static const QSet<QString> small = setOf(common);
    static const QSet<QString> capitals = setOf(names);
    // A single digit says no more than how many.
    if (word.size() == 1 && word.front().isDigit())
        return true;
    if (capitals.contains(word))
        return true;
    QString plain = word;
    plain.replace(u'’', u'\'');
    if (small.contains(plain))
        return true;
    if (!first || !plain.front().isUpper())
        return false;
    plain[0] = plain.front().toLower();
    return small.contains(plain);
}
