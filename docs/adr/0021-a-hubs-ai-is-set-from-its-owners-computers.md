# 21. A hub's AI is set from its owner's computers

- Status: accepted (#329)
- Date: 2026-12-01
- Builds on: [ADR 0012](0012-a-hub-is-managed-over-ssh.md) (the forced command), [ADR 0013](0013-one-writer-on-the-hub.md)
  (the daemon), [ADR 0008](0008-a-provider-per-ai-capability.md) (providers and the privacy rule)

## Context

A linked computer could see how its hub stood, sync with it and cancel its work, but setting the hub up worked only
on the hub itself, which for a container means `docker compose exec`. A real hub had hundreds of books failing one by
one because no AI server answered at `localhost` inside its container, and nobody was told.

Setting the hub up from a computer widens what that computer's key can do. A stolen or misused key could until now
read and change the libraries through sync, and unlink computers. With this it can also say where the hub sends the
books' text, and give the hub keys.

## Decision

- **Typed requests over the hub session, and nothing else**: `ai`, `ai-set` and `ai-test`, answered by the daemon.
  A change names a capability, a provider, an address, a model, whether hosted work is allowed, and a key; any other
  field refuses it whole. There is no edit of `config.json`, no path and no program: the providers are `off`,
  `ollama`, `openai`, `custom` and `gemini`, never a command or an agent that runs on the hub.
- **The owner's computers only**, looked up at every one of these requests and at `work-retry`, not only at the
  session's hello. Observers (ADR 0019) have a forced command of their own and reach none of them.
- **A computer never says where the hub's own secrets go.** `openai` takes no address, so `OPENAI_API_KEY` of the
  hub's environment goes to OpenAI alone; a key given here is kept under the address it was given for, and an address
  that changes doesn't take the key along. An address is http or https with a host, without user, password, query or
  fragment, and not link-local, where a cloud keeps a machine's own credentials.
- **Keys go in and never come out.** The hub keeps them in its own secrets (a file each, its user's alone, named by
  a digest), answers only whether one is set, takes what a server says back through a filter that blanks the key,
  and logs no request's content. A computer can't write or forget anything in a keyring.
- **Hosted work is confirmed.** A change that allows hosted work is made only with the number of books that wait,
  confirmed by the person; without it the hub answers that number and about how much would be sent, and changes
  nothing. More books than confirmed ask again.
- **Each change is recorded with the computer that made it**, before it is made (`ai-changes.json` in the hub's
  state, and the log); one that can't be recorded isn't made. The computer is the key's, whatever the request says.
- **A Test runs on the hub**, so it says what the hub can reach. It sends a fixed sentence and nothing of any book;
  to someone else's computer only where allowed, or after a yes to that one test.
- **A hub from before says so.** It refuses the request by name; the computer asks `ai` first, so such a hub is never
  sent a key.
- **Work that keeps failing stops.** Three jobs failing in a row for a reason that is the hub's (its AI unreachable,
  a key refused, no such model) stop the work, said once with what to do; one job is tried again every six hours, and
  `work-retry` or changed settings take it up at once. A book failing three times for a reason of its own is left
  alone until then.

## Consequences

- A computer of the owner's can point the hub at any server the hub reaches, and the hub then sends it books' text
  (hosted ones after the confirmation) and the Test's answer comes back, cut short. That is the point of the feature,
  and it also lets such a computer have the hub send one fixed request to an address inside the hub's network and see
  what an AI server's answer or error there says. A name that resolves to a link-local address isn't caught.
- An address on the person's own network counts as their own (ADR 0008): saving one with hosted work off sends to it
  without a question, as on a computer.
- An AI set on the hub by hand (an agent, a command) can be replaced from a computer, not set again from there.
- The estimate is reckoned from a few of the waiting books, and counts those whose graph a computer built already.
- The hub's libraries, backups and the choice of what its background work covers are still set on the hub.

## Alternatives considered

- **Syncing `config.json` to the hub**: every setting at once, commands and paths among them, with no check per field.
- **A shell for the owner's computers**: undoes ADR 0012.
- **Confirming on the hub**: the person would need the shell this avoids.
