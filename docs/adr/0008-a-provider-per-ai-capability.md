# 8. Each AI capability has its own provider, local unless the person allows a hosted one

- Status: accepted (#142)
- Date: 2026-11-21
- Builds on: #32 (the AI server), #72 (embeddings), #73 (reading aloud), #84 (recognition), #133 (AI Off),
  #138 (`ai.status`), [ADR 0005](0005-failures-are-codes-worded-where-shown.md) (codes),
  [ADR 0007](0007-a-books-meaning-indexed-here.md) (the meaning index)
- Served by: #143 (the registry), #144 (the Settings page), #145 (Gemini), #146 (voxtype), #147 (voices),
  #148 to #151 (dictation, voice, commands, transcripts)

## Context

Omabook asks models for six different things, and each grew its own way of being chosen:

- **Answers** and the **quick model** are one provider (`ai_provider`: `auto`, a harness, `anthropic`,
  `openai` with `ai_endpoint`, `command` or `off`) with two models (`ai_models`, `AiRequest::Tier`). `auto`
  follows Omarchy's default agent, so a new install sends book text to a hosted service before asking.
- **Handwriting** goes to a vision model on the AI server (`recognition.ink_model`), **speech** to a
  transcription server and then whisper.cpp (`recognition.transcription_url`, `whisper_program`), by the
  privacy rule of #84: own servers only, unless `recognition.hosted` *and* the one asking chose it.
- **Embeddings** go to the AI server or `meaning.url`, by the same rule with `meaning.hosted` (ADR 0007).
- **Reading aloud** is Piper, speech-dispatcher or an `/audio/speech` server (`read_aloud`), with
  `read_aloud.hosted`.

Three copies of the privacy rule (`RecognitionRoute::whyNot`, `AiReach::hosted`, `Voices`' server
check), four places a server is named, and one provider for answers whatever else is chosen. 0.3.0 adds
speech both ways (#146 to #151) and Gemini (#145): a person may want Claude to answer, Ollama to read
their handwriting, voxtype to hear them and Piper to read, and none of their recordings to leave the
computer.

## Decision

- **Six capabilities, each with its own provider and model**: `answers` (what a person reads: the
  companion, catch-ups, `omabook ask`, what a plugin writes), `quick` (reading and parsing into
  structure: the graph, look-ups, series), `handwriting` (a vision model reading ink, #84), `speech-to-text`
  (#84, #146), `text-to-speech` (#73, #147) and `embeddings` (#72). A request names its capability, as it
  names its tier today; `AiRequest::Tier` becomes the answers and quick capabilities.
- **Providers, and what each can serve**:

  | Provider | answers, quick | handwriting | speech to text | text to speech | embeddings | where |
  |---|---|---|---|---|---|---|
  | Claude API (`anthropic`) | yes | yes | | | | hosted |
  | Claude Code, Codex, Grok, Pi (harnesses) | yes | | | | | hosted |
  | Gemini API, with a key (#145) | yes | yes | yes | yes | yes | hosted |
  | Gemini through Antigravity's subscription (`agy`) | yes | | | | | hosted |
  | OpenAI | yes | yes | yes | yes | yes | hosted |
  | Ollama | yes | yes | | | yes | by its address |
  | Omarchy's local models | yes | where the model reads pictures | | | | this computer |
  | Another OpenAI-compatible server | yes | yes | yes | yes | yes | by its address |
  | voxtype (#146) | | | yes | | | this computer |
  | whisper.cpp | | | yes | | | this computer |
  | Piper, speech-dispatcher | | | | yes | | this computer |
  | A command (stdin to stdout) | yes | | | | | hosted |

  A server offers only what it is found to serve (its model list, its endpoints); a capability it lacks
  says so (`no-model`) rather than being guessed. Each provider is set up once (its address, program or
  key, keys in the keyring as today) and chosen by any capability it can serve.
- **One privacy rule, applied per capability**: a provider is the person's own (this computer, the
  tailnet, an address they marked as theirs) or hosted; a model whose name says it runs elsewhere
  (`...:cloud`) is hosted, and so is a command, since what it reaches can't be known. A hosted provider is
  used only when the person allowed hosted for **that capability**, said before anything is sent. Allowing
  Claude to answer allows nothing for handwriting or recordings.
- **Local by default**: a new install chooses, for each capability, the first own provider that is there:
  answers and quick Omarchy's local models, then Ollama; handwriting the same server's vision model;
  speech to text voxtype (Omarchy ships `voxtype-bin` in omarchy-pkgs; `voxtype transcribe` takes a WAV of
  16 kHz mono, converted to it first), then whisper.cpp; text to speech Piper with a voice, then
  speech-dispatcher; embeddings Ollama with `nomic-embed-text`. Where none is there the capability is
  unavailable and says what to install or choose; Omarchy's default agent is the first hosted choice
  offered for answers, never taken by itself.
- **Fallbacks stay on the same side**: a capability may list several providers, tried in order (voxtype,
  whisper.cpp, then a chosen server, #146), but never falls from an own provider to a hosted one unless
  hosted is allowed for it. Today's retry of a refused model (`modelToRetry`) stays within one provider.
- **AI Off stops every model, every sending and every analysis** (`ai_provider: "off"`, kept where it is
  so an older Omabook on the same file is off too): no capability has a provider, nothing is asked of any
  model on any server or program (voxtype and whisper.cpp included), nothing is sent, and nothing is read
  for meaning, handwriting or speech. A local voice that only reads the text is not AI: Piper and
  speech-dispatcher on this computer keep reading aloud, as they do today; a hosted voice stops.
- **One registry in the core** (#143) resolves a capability to a provider and model, and every use goes
  through it: the companion, the graph, recognition, the meaning index, reading aloud, the command line,
  the MCP server and plugins. A harness rule flags a provider made anywhere else. Its **status** per
  capability is `{available, hosted, provider, model, why}`, `why` a code worded where it is shown
  (ADR 0005): today's `ai-off`, `no-server`, `hosted-not-allowed`, `hosted-not-chosen`, `no-model`, and
  `not-installed`, `no-key`, `unreachable`.
- **A plugin may use all six capabilities** through `omabook.ai`, each through the registry with the
  provider and model the person chose: `ai.ask` for answers and quick (a model by name too), `recognize`
  for handwriting and speech to text (and dictation, #148; `omabook.recognize` stays as it is), `ai.speak`
  for text to speech, played by Omabook where the person can see and stop it, and `ai.embed` for
  embeddings, whose vectors the plugin keeps in its own folder, never in its data in the change log (ADR
  0007's reason). `ai.status({capability, model, hosted})` answers the registry's status for that
  capability; `recognize.status` stays, answering the same. A plugin never picks a provider.
- **What a plugin may send where**: to the person's own providers, whatever the capability serves; to a
  hosted one only when the person allowed hosted for that capability, and never more than they allowed
  (`hosted: false` keeps to their own). For answers and quick, where the plugin sends a prompt it wrote,
  leaving `hosted` out takes what the person chose, as #138 has it. For the other four, where it sends the
  person's own material whole (ink, recordings, the text of notes, what is read aloud), it must also ask
  for hosted (`hosted: true`), as #84 has it for recognition; without that a hosted provider is
  `hosted-not-chosen`. A private book's content (#127) goes hosted only by that same double choice.
- **AI Off for a plugin is AI Off**: every capability's status says `ai-off`, `ai.ask`, `recognize` and
  `ai.embed` refuse with it, and `ai.speak` reads only with a local voice, refusing a hosted one.
- **Today's settings carry over**: on the first start of a version with the registry, when config.json has
  no `capabilities`, it is written from the old keys, which are left as they are:
  - `ai_provider`, `ai_models`, `ai_endpoint`, `ai_command` become answers and quick, each with its model;
    `auto` becomes the provider "Omarchy's default agent", following it as today. A provider that is
    hosted gets hosted allowed for answers and quick, since that is where the text already went.
  - `recognition.ink_model` and `.hosted` become handwriting; `.transcription_url`, `.transcription_model`,
    `.whisper_program`, `.whisper_model` and `.hosted` become speech to text (voxtype is put first only
    where nothing was chosen); `recognition.own` becomes the list of own addresses for every capability.
  - `meaning.url`, `.model` and `.hosted` become embeddings (`meaning.all` stays the meaning index's).
  - `read_aloud`'s engine, voice, rate, program, server and `.hosted` become text to speech.

  Only a config.json written new starts local. Each person keeps the provider and models they use, and a
  test of #143 holds an old file to it.

## Considered options

- **One provider for everything** (today's answers): one hosted choice would take handwriting and
  recordings along, and only Gemini and OpenAI serve all six.
- **One "allow hosted" for all capabilities**: can't say "Claude may answer, my voice stays here", which is
  the choice people make.
- **Omarchy's default agent as the default for new installs** (today's `auto`): book text goes to a hosted
  service before the person was asked. It stays one choice away.
- **Local by default on upgrade too**: the companion would stop for everyone on Claude Code or the API the
  day they update, with nothing they changed.
- **A plugin choosing its provider**: the plugin would decide where the person's notes go.
- **Only answers and recognition for plugins** (0.2's API): a plugin that reads aloud or searches by
  meaning would run its own engine or server, outside the privacy rule and AI Off.
- **One hosted rule for every capability, answers included**: either every `ai.ask` of today's plugins
  would need `hosted: true`, or recordings and ink would go hosted on the person's choice alone.
- **One gateway (a LiteLLM-style proxy) in front of every provider**: another service to install and
  run, and voxtype, whisper.cpp, Piper and the harnesses aren't servers.
- **Hosted fallbacks by themselves** (try Gemini when Ollama is away): where text goes would change
  without asking.
- **AI Off also silencing Piper and speech-dispatcher**: a person who reads by ear would lose it, though a
  local voice that only reads the text is not AI.

## Consequences

- Settings has one AI page with six rows (#144), each with its provider, model, whether it may be hosted,
  and why it isn't available; the old dialog's AI part goes.
- The three copies of the privacy rule become the registry's one; `RecognitionRoute`, `AiReach`,
  `Embeddings::route` and `Voices::choose` ask it.
- A new provider is a row of what it serves and a class per capability it serves, tested against a fake
  (a server, a binary); a new capability (spoken answers, 0.4.0, uses text to speech) is a name and its
  providers.
- New installs answer only once a local model runs or the person picks a hosted one; the empty state has
  to say how, in one step.
- config.json keeps the old keys beside `capabilities` until a later version drops them; an older Omabook
  reads the old ones and ignores the new.
- Not every speech-to-text provider gives each word its moment (whether voxtype's `transcribe` does is
  #146's to find); a transcript without them says so (#146, #151), and whisper.cpp or a server is the
  choice where they are needed.

## As built in #143

Where the code asked for it, #143 differs from the decision above, as follows:

- **`capabilities` keeps what is new, and the providers stay set up where they are.** Each capability
  has `hosted` there, and answers and quick their `provider` (`ai_provider`'s words, with
  `"omarchy-default"` for `auto` and `"local"` for Omarchy's local models, then Ollama). The models stay
  in their keys (`ai_models`, `recognition.ink_model`, `.transcription_model`, `meaning.model`,
  `read_aloud.model`), and so do the other capabilities' providers (`recognition`, `meaning`,
  `read_aloud`): each provider is set up once, today's Settings dialog writes those keys, and an older
  Omabook reads them. The carry-over is accordingly only `hosted` (and answers' and quick's provider).
  #144 gives the other capabilities a `provider` of their own when the Settings page offers a choice.
- **The carry-over runs at start, not in Settings' upgrade.** It needs the privacy rule (is the server
  one's own?), which is above `foundation`; `AiPrivacy::carryOver` writes it when Omabook starts (the
  window and every command). A config.json that isn't there yet at that start is a new one, and starts
  local. Until a file is carried over (an older Omabook wrote it, or nothing has started since), the
  registry reads its capabilities from the older keys, with answers and quick going where they always did.
- **Quick work shares answers' provider** for now: one `AiProvider` serves both tiers, as today. Its own
  hosted choice holds all the same: where hosted is allowed for one and not the other, the registry's
  provider refuses the other's requests before anything is sent. A provider of quick's own is a change to
  `AiRegistry::answers` alone.
- **Today's Settings dialog** has no row per capability until #144: choosing an AI there chooses it for
  answers and quick and allows hosted for them, as choosing it always sent the text there; recognition's,
  the meaning index's and reading aloud's "hosted" switch their capability's.
- **Text to speech with the AI Off** is available with a local voice (its status says no `ai-off`), and
  `ai-off` where its voice is a server: a local voice only reads the text.
- **`ai.speak`** is read by Omabook, one at a time, and the plugin can stop it (`stop()`); showing it in
  the window, where the person can stop it too, is still to come.
- The registry is `AiRegistry` (`airegistry.h`), the privacy rule `AiPrivacy` (`aiprivacy.h`), and the
  names and codes `Capability` and `CapabilityLack` (`aicapability.h`). The harness rule is
  `rules/cpp/ai-only-through-the-registry.yml`.

## As built in #146

- **voxtype gives no word's moment.** `voxtype transcribe <file>` prints what it is doing, then the text
  after an empty line; it reads any WAV (resampling to 16 kHz mono itself), and a recording in another
  format is made one with ffmpeg first. A result says whether its words have their moments (`timed`), and
  the settings say it of the way in use.
- **Chosen before stays first.** Where config.json names a transcription server (`transcription_url`)
  or whisper.cpp (`whisper_program`, `whisper_model`), speech goes there first, as it did, and to
  voxtype last; otherwise voxtype, whisper.cpp, then the AI server. `voxtype_program` and
  `voxtype_model` sit beside them in `recognition`.
- **A voxtype that fails** (no model yet, say) hands the recording on to the next way, as a server
  without transcription does.
- **Installing it on Omarchy** is `omarchy-pkg-add voxtype-bin` and `voxtype setup --download` in a
  floating terminal (#156's), not Omarchy's dictation install, which would also make it the dictation.

## As built in #144

- **The AI page** (`AiSettingsDialog.qml`, a row per capability, its model `AiCapabilityRows`) shows each
  capability's status from the registry, its `why` worded in the window with what to do, and its choices.
- **Hosted is chosen in each row, never with a provider.** Choosing an AI on the page sets `ai_provider`
  and answers' and quick's `provider` and allows nothing (`Settings::chooseAiProvider`); `omabook ai use`
  still allows it for answers and quick, as typing it always sent the text there. The older keys'
  `hosted` (`recognition`, `meaning`, `read_aloud`) are written only as far as every capability they
  stand for allows it, and are followed in `capabilities` only when they are what changed.
- **Models and providers' set-up stay in their keys**, as #143 left them: each provider is set up once and
  an older Omabook on the same file reads them, and answers' and quick's models are each provider's own
  (`ai_models`), kept for when it is chosen again. `capabilities` gains a `provider` where the page offers a
  choice: speech to text (none for #146's order, the first there is of voxtype, whisper.cpp and the
  server, with a server or whisper.cpp named before going first; `"voxtype"` or `"whisper.cpp"` alone; or
  `"server"` first, then this computer; the registry follows it) and text to speech (the `read_aloud`
  engine, followed there). Speech to text's row says when its first way gives no word timestamps (`timed`,
  #146) and offers voxtype's install on Omarchy, which #146 had put in the old dialog. Handwriting has
  the AI server only, and embeddings a server (the AI server unless an address is given), until Gemini
  and more voices come (#145, #147): each is an id more in the row's `offered`.
- **AI Off** is a switch at the top of the page; on again, answers come back to the provider
  `capabilities` kept for them.

## As built in #145

- **Gemini is one provider with a class per capability**, all on its own REST API (v1beta, checked against
  Google's documentation on 2026-11-21; `gemini.h` has the shapes): `GeminiProvider` streams answers and
  quick work (`streamGenerateContent?alt=sse`), `GeminiVision` shows ink as an inline PNG and
  `GeminiTranscription` sends a recording inline (`generateContent`), `GeminiVoice` asks for audio with
  a prebuilt voice, and `Gemini::embed` uses `batchEmbedContents`. The key is sent in `x-goog-api-key`,
  never in the address.
- **One key, in the keyring** (`gemini`), else `GEMINI_API_KEY`; given in any row Gemini is chosen in.
  config.json's `gemini` keeps only an address (for a proxy or a test) and a model per capability
  (`gemini.models`), as Gemini's model names mean nothing to another provider; answers' and quick's
  models are under `ai_models.gemini`, as every answering provider's are.
- **Chosen per capability** where #144 keeps the choice: answers and quick by `ai_provider: "gemini"`;
  handwriting, speech to text and embeddings by `capabilities.<name>.provider: "gemini"` (speech to text
  then goes to Gemini alone, never on to this computer's ways); text to speech by `read_aloud.engine:
  "gemini"`, which #147's further voices sit beside in the row's `offered`.
- **Always hosted**: each capability uses it only where hosted is allowed for that one; without a key its
  status is `no-key`, and with the AI Off Gemini's voice stops too.
- **Models by default**: `gemini-4-hydrogen` for answers, `gemini-3.5-flash-lite` for quick work,
  `gemini-3.8-flash` for handwriting, `gemini-3.5-transcribe` for speech (each word's moment, by
  `audioTranscriptionConfig.wordTimestamp`; another model is asked for a transcript in words, without
  them), `gemini-3.8-flash-tts` with the voice Kore for reading aloud, and `gemini-embedding-001`
  (768 dimensions, with a retrieval task type) for embeddings.
- **A recording is sent whole, inline**: one over 14 MB (20 MB a request, in base64) is refused with
  `RecordingTooLarge` rather than cut; the Files API is left for when it is needed.
- **Its errors are codes**: a refused key (`API_KEY_INVALID`, 401, 403) is `GeminiRefusedKey`, no key
  `GeminiNoKey`, a blocked prompt `AiDeclined`, a sentence without sound `GeminiNoSound`, and the rest
  the codes every server's errors are (`AiFailures::ofServer`).

## As built in #147

- **Text to speech's providers** are `read_aloud.engine`'s: automatic (Piper with a voice, else
  speech-dispatcher), `piper`, `speech-dispatcher`, `server` (an OpenAI-compatible `/audio/speech`, the
  AI server unless `url` names one), `openai` and `gemini` (#145). `openai` is a `ServerVoice` at
  OpenAI's address (`read_aloud.openai_url` for a proxy or a test) with its model
  (`read_aloud.openai_model`, `gpt-4o-mini-tts` by OpenAI's API reference of 2026-11-22) and its
  thirteen voices; its key is the one OpenAI answers with (`OPENAI_API_KEY`, else the keyring's for its
  address), given in the row. Like Gemini's, it is always hosted: it reads only where hosted is allowed
  for text to speech, never with the AI Off, and says `no-key` without a key.
- **Voice and speed per provider**: `read_aloud.voices` keeps `{voice, rate}` for each engine, as one
  engine's voice means nothing to another; `voice` and `rate` beside it stay the engine in use's, which an
  older Omabook reads. A config.json without `voices` has its one voice for every engine, as before.
  Gemini's voices take no pace, and the row says so.
- **The row's preview** (`VoicePreview`, "Hear It") reads a sentence in the window's language with the
  voice the registry gives the person's own use, so the privacy rule and AI Off hold for it as for a book.
- **Switching provider mid-book** keeps the place: while a book is read, `ReadAloud` follows the settings,
  and where what reads changes (`Voices::reader`: the engine and its set-up, not its voice or pace) the
  narration is given the new voice, which reads the same sentence again; one that may not read now (a
  hosted voice with the AI turned off) stops it and says why.
- **A plugin reading aloud** (`ai.speak`) is shown where the person can stop it: `AudioDevices` knows who
  speaks, as it knows who records, and `ReadAloudBar` names the plugin over the page, or over the shelf;
  Shift+R, or the bar's stop, stops it, and the plugin's promise is kept as for its own `stop()`.

## As built in #148

- **Dictation is speech to text, one field at a time** (`Dictation`, `dictation.h`): what is said is heard as
  16 kHz mono and kept in memory (`DictationClip`, at most five minutes), written as a WAV to a folder of its
  own for the way the registry gives (`RecognitionQueue`, with no library: nothing is kept in the change
  log), and gone once it is written out. A WAV is what voxtype and whisper.cpp read as it is, so dictation
  needs no ffmpeg.
- **Hosted as for a recording**: Omabook's own note fields ask for hosted, so a hosted provider writes out
  dictation only where the person allowed hosted for speech to text; a plugin's view must say `hosted: true`
  as well, as `recognize` has it. With the AI Off there is no microphone and nothing listens, voxtype's own
  dictation included.
- **voxtype's own dictation, where chosen** (`recognition.dictation: "voxtype"`, a choice in the speech to text
  row where voxtype is found): `voxtype record start --type --no-auto-submit --no-osd`, then `stop` or
  `cancel`, so voxtype's daemon listens and types the words into the field that has the keyboard, with no
  Enter after them and no overlay over Omabook's own mark (`VoxtypeDictation`). It is this computer's, so it
  needs no hosted choice; it is still never started with the AI Off.
- **The person starts it**: a field listens only when its microphone (`DictationButton.qml`) is pressed, by
  mouse, finger or pen, or its key is pressed in it (Ctrl+M, `DictationKeys`): held, it is push to talk; a
  quick press listens until the next. While it listens the mark at the top of the window says who listens
  (Omabook, the plugin, or voxtype), and Stop, the microphone, the key or Escape ends it. The key is not in
  keys.json: it belongs to the field that has the keyboard, not to a place of the window.
- **Plugins** get the same microphone for their views' text fields (`DictationButton { target; plugin;
  hosted }` under `import Omabook`); the plugin never has the recording, only the words it puts in the field.

## As built in #149

- **Spoken answers are dictation and text to speech, nothing of their own** (`SpokenAnswer`,
  `spokenanswer.h`): the question is heard by #148's `DictationButton` and `Dictation`, so it goes the
  ways speech to text goes, hosted only as for a note; the answer is read by the voice the registry gives
  the person's own use (`AiRegistry::voice`), a sentence at a time by a `Narration` of one section, so a
  local voice reads and a hosted one only where it is allowed, as for a book. No capability was added.
- **Said, then read**: a question heard is asked as soon as its words are in the field, and its answer
  is read once it is written, not as it streams; a typed question's answer is only shown, and the
  answer's "Read aloud" reads it on asking. Markdown is read as its text, without its marks.
- **One voice at a time**: while an answer is read, `AudioDevices` names the AI as it names a plugin
  reading (`ai.speak`), so the bar over the page or the shelf shows it with its stop, and Shift+R stops
  it; pressing the microphone again stops it before it listens, and a book being read aloud pauses.
- **Where**: the companion's question and "ask about your library" (`AskDialog`'s `voice`); "Change
  Omabook" takes no voice. With the AI Off there is no microphone, as for a note.

## As built in #151

- **Recordings are written out a piece at a time** (`Transcriber`): five minutes each, cut as a WAV of 16 kHz
  mono (`RecordingPieces`: a WAV of 16-bit samples and Ogg Opus by Omabook itself, anything else through
  ffmpeg), which every speech-to-text provider takes at once, Gemini's inline audio of up to 14 MB too. Each
  piece goes the ways the registry gives speech to text, through a `RecognitionQueue` of the transcriber's own,
  so the privacy rule, AI Off and the waiting for a server that is away hold as for one recording; with the
  AI Off nothing of the recording is read at all. A word's moment is counted from the recording's start; one
  said across two pieces may come out in either.
- **Kept on this computer, not in the change log** (`TranscriptStore`, the data folder's
  `omabook/transcripts`): by the SHA-256 of the recording, which is the library's hash of a book's file, each
  piece the moment it is written out, then the whole. Stopping loses at most the piece under way; started
  again, it goes on from there. Hours of words in the log would go to every computer, and each writes out
  what it has, as the meaning index is kept (ADR 0007). `omabook.recognize.audio` keeps its results in the
  plugin's data as before.
- **One recording at a time for everyone**: the window's transcriber is the plugins' too
  (`ScriptServices::transcriber`); a plugin without a window makes one of its own.
- **A recording in the library is a book** (`RecordingBook`): MP3, M4B, M4A, AAC, Ogg, Opus, FLAC and WAV are
  formats Omabook reads, last in its order, whose text is the transcript in chapters of ten minutes named by
  their moment. Before it is written out, opening it says how (`NotTranscribed`). Written out from the
  window, its words go into the shelf's search (`BookWords`, #136), and the reader, the search in a book, the
  command line and the MCP server read it as any book.
- **Started by the person in the window** (Write Out in the details, Shift+E): it asks for hosted, as reading a
  note does (#84), so a hosted way is taken only where they allowed one for speech to text. Starting another
  recording stops the one under way, kept as far as it got.
- **A plugin's one call** is `omabook.recognize.transcript(file, {language, hosted, again, onProgress,
  onWaiting})`, whose promise has `stop()`; the Notebooks plugin can move onto it from `recognize.audio`.

## As built in #150

- **Voice commands are dictation and a grammar, the model last** (`VoiceGrammar`, `VoiceCommands`): what is
  said is heard by #148's `Dictation` (`listenForCommand`: Omabook's own, so hosted only as for a note, and
  never voxtype's own dictation, which would type it), and understood by phrases over the command table in
  the five languages of the window, its own first; only a transcript no phrase is goes to the model, as quick
  work through the registry's answerer, sent the words said and the commands it may answer with, nothing of
  the book. Its answer is a command's id or `none`; anything else is not understood, and said so. No
  capability was added.
- **What the table hasn't**: three commands are only said, with what was said beside them:
  `spoken.chapter` (a chapter by its number: the entry of the contents whose title numbers it, else that
  place at the top level), `spoken.highlight` (the selected words, in the first colour) and
  `spoken.meaning` (the selected word, or the one said, asked of the companion, whose answer is read aloud
  as #149's). Every other phrase runs its command as its key does (`win.run`), and says so where that
  can't be done now.
- **The person starts it**: `reader.voice` (Ctrl+M on the page) held is push to talk, a quick press listens
  until the next; the reading bar's Speak does the same by mouse, finger or pen. A Shortcut is told only of
  the press, so the key's release is watched on the window (`HeldKeys`). In a note or a question field
  Ctrl+M stays that field's dictation. While it listens the mark at the top says "Listening for what to do",
  with Stop; Escape lets go of what was said. With the AI Off nothing listens.

## As built in #169

- **OpenAI's voices speak two APIs** (`OpenAiVoice`): `/audio/speech` (`ServerVoice`) for the models that still
  have it, and the Realtime API (`RealtimeVoice`, a WebSocket by Qt WebSockets, so `qt6-websockets` is a
  dependency) for the ones that speak only there, `gpt-realtime-…`, among them `gpt-realtime-2.1-mini`, which
  OpenAI's deprecations page names as the successor of every `/audio/speech` model, all shut down on
  2027-01-06 (checked on 2026-11-22). The default stays `gpt-4o-mini-tts` until OpenAI says it is gone; then
  the same sentence is read by the successor, the default is kept as retired (`read_aloud.openai_retired`,
  #162's), and from then on the default is the successor (`Voices::openAiDefault`).
- **A sentence is a response out of band** (`conversation: "none"`): the session is told to read the text as
  it is written, in a voice and at a pace (0.5 to 1.5 of the voice's own; the API's is 0.25 to 1.5) that
  can't change once it has spoken, so one session is kept while they stay and another opened when they
  change. Its sound (PCM, 24 kHz mono) is played whole, as `/audio/speech`'s WAV is. Stopping a sentence
  being made lets its session go.
- **The same rules**: it is OpenAI's provider with OpenAI's key, so hosted only where allowed for text to
  speech, never with the AI Off; the preview and the reading bar's stop hold for it as for every voice.
  `read_aloud.openai_realtime_url` names the Realtime API for a proxy or a test, else it is `openai_url`'s
  host over `wss://`. Its errors are codes: a refused key `VoiceKeyRefused`, a model gone
  `VoiceModelRetired`, an answer without sound `VoiceNoSound`, the rest `VoiceServerFailed` with what it said.

## As built in #170

- **Handwriting has a server of its own**: `recognition.ink_url`, an OpenAI-compatible server it alone is
  sent to, its key kept in the keyring for that address and its model `ink_model` (else the first the
  server lists), set up in the row as speech to text's and the meaning index's are. Without one it is the
  AI server, as before, so an older config.json reads on unchanged. The privacy rule takes that address
  for handwriting alone. Every capability that can use a server now names its own but quick work, which
  still shares answers' provider (as built in #143).
- **Each row says what it is used for**, from the code's uses: answers the companion (its answers,
  catch-ups, who's who), asking about the library, connections between books, Change Omabook and what
  plugins write; quick work the knowledge graph (`Prompts::graphExtraction`), the library's series and
  collections, a book's details, finding books by a description, the companion's suggested questions and
  the voice commands the grammar doesn't know; handwriting notes, book ink and Notebooks' pages; speech to
  text dictation, voice commands and recordings written out; text to speech reading aloud and spoken
  answers; embeddings Find by meaning and plugins' `ai.embed`.
- **A row's Test** (`CapabilityTest`) sends one small real request through exactly what the registry gives
  that row for the person's own use: answers and quick a two-word reply, each on its tier; handwriting a
  drawn "OK"; speech to text a bundled clip, to the first way only; text to speech a sentence (Hear It's);
  embeddings one vector. Its outcome is the reply and the time, or a code the row words (`no-route`,
  `refused-key`, `no-model`, `timeout`, `hosted-not-allowed`, `ai-off`, else `failed`) beside the failure's
  own words; a recognizer's failure carries its code for it (`Recognition::Failure::code`). A test the row
  would refuse as hosted asks first, and on a yes goes through a copy of the settings that allows hosted
  for that capability alone; nothing is tested with the AI Off, not even a local voice. Picking a model
  from the server's list, and offering a missing one, is #172's.

## As built in #172

- **A missing model is found where the failure shows** (`ModelHelp`, `modelhelp.h`): Find's pane, the AI page's
  row (once its Test found the model missing: opening a row asks no server anything) and a plugin (`ai.status`'s `remedy`, `ai.remedy`) ask the capability's
  server what it has (`ModelScout`: Ollama's `/api/tags` and `/api/show`, else the OpenAI-compatible
  `/models`), sending only model names, and nothing with the AI Off. Where the model asked for isn't there, or
  is there and can't do it (a main model that doesn't read pictures, asked to read handwriting), one on the
  server that fits is offered; fit is what Ollama says a model does (`capabilities`: `vision`, `embedding`,
  `completion`), else its family and name (`ModelFit::fit`), and a model that can't be told is never offered.
- **Else a small, well-known one is suggested**, kept in the code with its download size (`ModelFit::suggested`:
  `nomic-embed-text` for embeddings, `qwen2.5vl:3b` for handwriting, `llama3.2:3b` and `:1b` for answers and
  quick), downloaded onto an Ollama server with one press through `/api/pull`, its progress shown, then chosen
  for the capability in the key its provider keeps it (`ModelFit::choose`). Speech either way has none: Ollama
  serves neither, and this computer's ways are installed in their rows. A server that isn't Ollama is only
  told what it lacks.
- **Find's pane says why** (`MeaningFinder::why`, from the failure's code): no model, the server away, its key
  refused, hosted not allowed, the AI Off, no server; said until Index is pressed again, which shows at once.
- **Handwriting's own server** (#170's `recognition.ink_url`, else the AI server) is the one looked at and sent a
  download (`ModelFit::placeOf`).
- **Seams left**: #170's Test can report a missing model through the same `ModelHelp`, and #175's discovery on Ollama and Hugging Face replaces the kept list in `ModelFit::suggested`.

## As built in #174

- **A fallback per capability, for a first that can't be reached** (`AiFallback`, `aifallback.h`): kept in
  `capabilities.<name>.fallback` as `{to, url, model, hosted}`, `to` being `this-computer`, `server` or `none`, its
  key in the keyring by its address. Only a server is passed over, and only when no connection to it can be made
  (`ServerReach`: tried for a second at most, what it came to held ten seconds when there and thirty when away, so
  nothing hangs and the first is tried again by itself); one that answers with an error is kept, and its error
  shown. A harness, a command, Omarchy's local models and Gemini have no fallback.
- **Each capability's default** (`AiFallback::rule`): embeddings and handwriting fall back to Ollama on this
  computer (`http://localhost:11434/v1`), speech to text to voxtype and whisper.cpp (the server's way goes after
  them), text to speech to Piper or speech-dispatcher, each only where the first isn't this computer already.
  Answers have none unless one is chosen in their row. Quick work never falls back: it shares answers' server
  (as built in #143), so with answers on their fallback its requests are refused before anything is sent
  (`AiQuickWaits`, `unreachable`), and as a graph request that failed marks nothing as built, the same pages go
  to the server once it is back.
- **The same rules**: the fallback goes through the registry as the first does, so nothing falls back with the AI
  Off; a fallback that is someone else's computer is used only with its own `hosted` allowance, and never for
  one who kept to their own (`hosted: false`, or not asked for where it must be).
- **Embeddings stay consistent by keeping the model**: of the three ways (search with the model a book was
  indexed with, index again, or one model on both), the fallback is always asked for the first's model, so
  what either made is searched together; a fallback without it says `no-model`, and #172's help offers it there.
- **Visible where it is used**: the status says `fallback` and `first` (the host away), which a plugin's
  `ai.status` answers too; the row's summary and its "When it can't be reached" part say it, Find names the
  server away, and the companion's answer carries the note `AiAnsweredInstead`. Each row's fallback has its own
  Test (`CapabilityTest::run(…, fallback)`), through a copy of the settings that tries it as though the first
  were away (`AiFallback::tryInstead`); with none to try it says `no-route`.

## As built in #175

- **Discovery on two sites, by capability** (`Discovery`, `modeldiscovery.h`, for what is known without the network;
  `ModelSearch`, `modelsearch.h`, for asking): Ollama documents no API to search its library (its API is a server's
  own, checked on 2026-11-22), so its search page, `ollama.com/search?q=…&c=…`, is read by the marks it gives its own
  tests (`x-test-search-response-title`, `x-test-capability`, `x-test-size`, `x-test-pull-count`), a result for
  each size; each one's size and licence come from its registry's manifest (`registry.ollama.ai/v2/…/manifests/…`,
  the licence's layer). Hugging Face's Hub API (`/api/models?search=…&pipeline_tag=…&filter=gguf&sort=downloads`)
  is searched by task (`image-text-to-text` for handwriting, `feature-extraction` for embeddings,
  `text-generation` for answers and quick work), its licence from its `license:` tag, and a repository's files
  (`/api/models/<repo>/tree/main`) give the GGUF Ollama would pull (`hf.co/<repo>:<quant>`, Q4_K_M first, with a
  vision model's mmproj); one without a GGUF is left out. Ollama's categories are `vision` and `embedding`.
- **Speech either way** isn't served by Ollama: whisper.cpp's models (`ggml-*.bin` of `ggerganov/whisper.cpp`) and
  Piper's voices (`*.onnx` of `rhasspy/piper-voices`, with their `.onnx.json`) are files of the Hub, downloaded
  where those engines look (`$XDG_DATA_HOME/whisper.cpp/models`, `$XDG_DATA_HOME/piper-voices`), then chosen:
  whisper.cpp with that model for speech to text, Piper with that voice for text to speech. voxtype keeps its own
  (`voxtype setup --download`, #146).
- **Fit by memory**: what a model needs is its download and room for a context on top (`Discovery::needs`), from
  the files' sizes, or for Ollama's library from its parameters at Q4_K_M where the manifest doesn't say. It is
  marked as fitting the GPU's free memory, the computer's (slower), too big, or can't be told: this computer's
  memory is read from `/proc/meminfo` and each GPU's `mem_info_vram_*`; a server elsewhere doesn't say its own, so
  there it is shown and not judged. That includes a fallback server (#174) chosen for the capability.
- **Install and choose with one press**: onto the capability's Ollama server, the one #172's `ModelFit::placeOf`
  gives, by `/api/pull` with its progress, then chosen in the key its provider keeps it; the row then runs its
  Test once (#170). A model that runs on Ollama's computers (`:cloud`) is marked hosted and installed only where
  hosted is allowed for the capability (`ModelHosted`).
- **Privacy**: nothing is asked until the person searches; a search sends only the words typed and the kind of
  model (as GETs, nothing in a body), never a book, a note or a recording; with the AI Off nothing is searched.
- **Where it shows**: "Find a Model…" in each row of the AI page (`ModelFinder.qml`) and with #172's offer of a
  missing model, in the row and in Find's pane. `ModelFit::suggested` stays the one offered without a search.

## As built in #204

- **Ollama is asked by its own API** (`OllamaProvider`, `/api/chat` at the server's root), not the OpenAI-compatible
  one beside it, which can't say how much room a request gets. Ollama gives a model 2048 or 4096 tokens unless told
  more and keeps a longer prompt's end: a section for the graph (some 6,000 tokens with its instructions) reached
  the model as its last 2,000, without the instructions or the JSON asked for, so `gemma4:e2b` wrote about the book
  and nothing was found. Each request now asks for the room it needs (`num_ctx`: what it sends at three characters
  a token, and 4,096 more for the answer and any thinking, as a power of two from 8,192 to 131,072, so requests of
  one size share a loaded model). Only the `ollama` preset goes this way; another server, hosted or own, is asked
  by Chat Completions as before, with nothing of Ollama's.
- **Work read into structure says its shape** (`AiRequest::format`, a JSON Schema; the graph's is
  `Prompts::graphExtraction`'s): Ollama holds the model to it (`format`), the others go by the prompt. Such an
  answer is of use only whole, so it is held until it ends, and one cut off where the room ran out
  (`done_reason: "length"`) is asked again with twice the room; prose is shown as it is written and never asked
  twice. Thinking comes apart (`thinking`) or between `<think>` tags in the answer, and is left out as before.
- **An address works with or without `/v1`** (`AiEndpoints::apiUrl`): one that is only a server's
  (`http://desktop:11434`) gets `/v1`, where every OpenAI-compatible server has its API; one with a path keeps it.
  The AI server's (`ai_endpoint.base_url`) and the meaning index's (`meaning.url`) are read so.

## As built in #384

- **Seeing pictures is a seventh capability** (`pictures`, `Capability::Pictures`; the spec is #369): a picture and what
  is asked of it in words go to a model that sees, and its answer comes back as text. Everything above that says
  six holds for seven: its own provider and model, its own `hosted`, the one privacy rule, AI Off, the registry and
  its status, a row on the AI page with its Test, and `omabook info --json` and the MCP server's `info`, which list
  every capability.
- **Not a kind of recognition.** Recognition answers with the words written or said and their moments, kept by the
  queue and the store (`Recognition::Kind`, `RecognitionQueue`); a picture is answered with whatever was asked for,
  which the one asking reads (a shelf's spines, #385). Handwriting's hosted choice is not this one's, either: a
  person may send ink to a hosted model and keep the photos of their home on their own servers. The two share only
  how a picture is sent to a server of the OpenAI-compatible API and how its answer is read (`PictureRequest`,
  `picturerequest.h`), taken out of `Recognizers::Vision`, which sends what it sent before. The text chat's message
  (`AiRequest`) carries no picture.
- **One call** (`AiRegistry::see(settings, picture, prompt, hosted asked, timeout)`): one picture, as the bytes of its
  file and their type, and a prompt, to the provider chosen for seeing pictures; the model's text, or a failure.
  It waits for the answer, so it is for a thread of its own or the command line, as `Embeddings::embed` is. The
  route is `Seeing::route` (`seeing.h`), which only the registry asks (the harness rule has it).
- **Set up with the capability itself**: `capabilities.pictures` keeps `hosted`, `provider` (`gemini`, or none for a
  server), `url` (an OpenAI-compatible server pictures alone are sent to, its key in the keyring by its address) and
  `model`. Nothing older reads these, so they need no key of their own beside `capabilities`. Without a `url` it is
  the AI server, with `model` or else its main model; a server of its own with no model named is asked which it has,
  and the first that runs on it sees. Gemini sees with `gemini.models.pictures`, else `gemini-3.8-flash`.
- **On the person's own server by default, and nowhere else unasked**: a config.json carried over from before has
  hosted not allowed for seeing pictures, whatever it allowed for the others, and so has one that has `capabilities`
  without `pictures`. A hosted server, a model that runs elsewhere (`...:cloud`) and Gemini are refused with
  `SeeingHosted` (`hosted-not-allowed`) until hosted is allowed in its row; one asking who kept to the person's own
  is refused with `HostedNotChosen`. With the AI Off it is `AiOff`, and with no AI server and none of its own
  `SeeingNoServer` (`no-server`): each before anything is sent.
- **A model that can't see says so**: a server's error that speaks of the image or of vision is `SeeingNoVision`
  (the row's `no-model`, so #172's help offers one that can, fit as for handwriting: Ollama's `vision`, else its
  name); no picture at all is `SeeingNoPicture`; the rest are the codes every server's errors are
  (`AiFailures::ofServer`), and Gemini's `GeminiRefusedKey` and `AiDeclined`.
- **A fallback only where one is chosen** (#174's `if-chosen`, as answers have it): a model that sees is rarely on
  this computer as well, so none is taken by itself.
- **The row's Test** shows the model handwriting's drawn "OK" as a picture and asks which word it is.
- **Plugins** are told its status (`ai.status({capability: "pictures"})`), where a hosted provider must be asked for
  as for the other capabilities that send the person's own material; a call to show a picture (`ai.see`) is not
  built.
