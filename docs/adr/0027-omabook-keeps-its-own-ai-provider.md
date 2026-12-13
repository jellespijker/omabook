# 27. Omabook keeps its own AI provider; shelfkit's serves the second app

- Status: accepted (#412)
- Date: 2026-12-13
- Builds on: [ADR 0008](0008-shared-parts-come-from-shelfkit.md) (parts from shelfkit), [ADR
  0008](0008-a-provider-per-ai-capability.md) (a provider per capability), [ADR
  0005](0005-failures-are-codes-worded-where-shown.md) (codes), shelfkit's
  [ADR 1](https://github.com/jellespijker/shelfkit/blob/main/docs/adr/0001-a-kit-of-leaves-pinned-as-a-submodule.md)

## Context

shelfkit has a provider of language models (jellespijker/shelfkit#3), which a second app uses. ADR 0008
left open whether Omabook moves onto it. To make the move possible, jellespijker/shelfkit#7 gave the
kit's provider what Omabook's had and the kit lacked: the answer as it is written, a conversation, a
JSON Schema for the answer, another model once after a refused one, Grok and Pi, and a report of each
request for the app's log. Each is off by default.

With those in the kit, here is what Omabook's provider does that the kit's still does not:

- **The Anthropic API** is asked with effort `medium`, its prompt cache, room for 64,000 tokens, and the
  API's own fallback when a safety classifier declines (`fallbacks`, for the models that take it). A
  `refusal` stop is `AiDeclined`. The kit sends none of these and gives an answer 8,000 tokens.
- **A server** (`AiServer`) reads its key from the keyring each time it is asked, finds its model in the
  server's list when none is chosen (never one that runs elsewhere, `...:cloud`), and drops a thinking
  model's `<think>` (`ThinkingFilter`).
- **Ollama** is asked by its own API, with the room a request needs (`num_ctx`, #204) and twice that when
  an answer with a shape is cut off. The kit speaks Ollama's OpenAI-compatible API, which has neither.
- **Antigravity and Gemini**, and the capabilities, their fallbacks and the privacy rule (ADR 0008),
  which shelfkit#7 already left to each app.
- **A harness**: the account helper is asked before each question, so an account switched in Omarchy
  counts from the next one; the kit asks once, when the provider is made, and waits for it. A
  conversation is written out under "Reader:" and "You answered:", the kit's under "User:" and
  "Assistant:". `--model` for a whole command or tool call (`Ai::ModelOverride`) comes in through
  `modelFor`.
- **Failures**: a key a server says back is blanked from its words before they go anywhere (#329).
  A 401 without a key is `AiWantsKey`, and a 503 is a limit. A missing model keeps what the server said
  (`AiNoModelSaid`). A replaced model is noted per tier (`AiMainModelReplaced`, `AiQuickModelToDefault`).
  A program that won't start is named by its name and its path. The kit has none of these, and its
  sentences are Omabook's to word in five catalogs.
- **Estimates**: `GraphBatch::Plan` and `AiUpdate::Plan` round characters down to tokens; `AiEstimate`
  rounds them up, so a batch's count would move by a token.

Moving would mean an adapter from the kit's `AiProvider` (a prompt and turns, `answered`) to Omabook's
(`QList<AiMessage>`, `finished`, which 44 files use), a table from the kit's codes to Omabook's, and
the kit's harnesses beside Omabook's Anthropic, server, Ollama, Antigravity and Gemini providers. What
the kit would hold of Omabook's is the harness runner, about 200 lines, and the adapter is nearly as
long. Each item above is either Omabook's own choice (effort, cache, the keyring, its words) or would
have to go into the kit first, and every one of those would show: a cut-off answer, a lost cache, a
sentence that changes, or a key in a log.

## Decision

- **Omabook keeps its own provider** (`ai.h`, `openaiprovider.h`, `ollamaprovider.h`,
  `geminiprovider.h`, `aifailures.h`) and its own `Failure` codes. It does not take `shelfkit_core`'s
  provider, `Ai::provider`, `AiEstimate` or `shelfkit::Failure`.
- **The kit's provider serves the second app.** shelfkit#7's parts stay: they are what a second app
  asked for, off until it asks.
- **A fix both need goes to each, by its own ticket.** When a change to Omabook's provider would be made
  for the same reason in the kit (as blanking a key, #329, is: jellespijker/shelfkit#8), a kit ticket is
  deposited beside it.
- **This is decided again only if the two would change together**: if the kit gains what is listed
  above for a reason of the second app's own, or if Omabook drops what keeps it apart.

## Consequences

- The graph view stays the only part Omabook takes from shelfkit (#389). The pin in `external/shelfkit`
  moves only when the graph view needs it.
- Two providers, each a few hundred lines, are kept by the same author. shelfkit's ADR 1 names the way
  for copies, a check that flags drift; it is needed only if one begins to be copied from the other.
- Omabook's MCP tools, `omabook info --json`, the models and sentences people see, and its log lines
  stay exactly as they were.
