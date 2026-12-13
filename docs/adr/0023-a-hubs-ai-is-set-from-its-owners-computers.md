# 23. A hub is set up from its owner's computers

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
books' text, give the hub keys, make and set aside libraries, stop or pause the hub's work, and set up where its
snapshots go and put a book back from one.

## Decision

- **Typed requests over the hub session, and nothing else**, answered by the daemon (`HubSetup`): `ai`, `ai-set` and
  `ai-test`; `libraries`, `library-make` and `library-keep`; `work-set` (and `work`, which says the choice); `backups`,
  `backup-setup`, `destination-add`, `destination-remove`, `backup-hour`, `backup-snapshots`, `backup-diff` and
  `backup-restore`. Each takes its own fields, each of its type, and any other field refuses it whole. There is no
  edit of `config.json`, no path and no program: the providers are `off`, `ollama`, `openai`, `custom` and `gemini`,
  never a command or an agent that runs on the hub.
- **Names, never paths.** A library is a folder's name in the hub's folder of libraries (letters, digits, spaces,
  dashes and underscores); setting one aside leaves its folder as it is and only stops the hub keeping it. The
  snapshots are made in the hub's state folder. A destination on the hub's own disks is a folder inside its
  destinations folder (`/destinations`, or `$OMABOOK_HUB_DESTINATIONS`); one away is a kind restic reaches over the
  network (`sftp:`, `rest:`, `s3:`, `b2:`, `azure:`, `rclone:`) or another hub (`hub:`), never `local:`; and its
  credentials are only the variables those backends read, none naming a file or a command
  (`RESTIC_PASSWORD_COMMAND` is refused).
- **The owner's computers only**, looked up at every one of these requests and at `work-retry`, not only at the
  session's hello. Observers (ADR 0019) have a forced command of their own and reach none of them.
- **A computer never says where the hub's own secrets go.** `openai` takes no address, so `OPENAI_API_KEY` of the
  hub's environment goes to OpenAI alone; a key given here is kept under the address it was given for, and an address
  that changes doesn't take the key along. An address is http or https with a host, without user, password, query or
  fragment, and not link-local, where a cloud keeps a machine's own credentials.
- **Keys go in and never come out.** The hub keeps them in its own secrets (a file each, its user's alone, named by
  a digest), answers only whether one is set, takes what a server says back through a filter that blanks the key,
  and logs no request's content. A computer can't write or forget anything in a keyring.
- **Hosted work is confirmed.** A change that allows hosted work, or that sets hosted work going on more books than it
  was (switching it on, more libraries, the end of a pause), is made only with the number of books that would wait,
  confirmed by the person; without it the hub answers that number and about how much would be sent, and changes
  nothing. More books than confirmed ask again.
- **A recovery key is shown once and kept nowhere on the way.** Setting the snapshots up, or adding a destination,
  answers its key in that one answer; the hub keeps it as their password, and neither the hub's log, its record of
  changes, the session nor the computer keeps it. The window shows it until the person says they kept it, or the
  panel closes. A book is put back only with `"confirmed": true`, which the computer sends after asking the same
  question it asks for one of its own books, having shown what changed since the snapshot.
- **Each change is recorded with the computer that made it**, before it is made (`ai-changes.json`,
  `library-changes.json`, `work-changes.json` and `backup-changes.json` in the hub's state, and the log); one that
  can't be recorded isn't made. The computer is the key's, whatever the request says. No key or credential is
  recorded, only that one was given and the credentials' names.
- **The model that sees pictures is set the same way** (#457): `ai-set` and `ai-test` with `"capability": "pictures"`,
  for the spines in the photos a phone sends the hub. Its providers are `ai-server` (the hub's AI server), `custom` (by
  its address, held to the same checks) and `gemini`; a key only for the last two. Hosted is its own choice, off
  unless said, and asks no count of books, since none is sent to it: only photos the person had a phone send.
- **A Test runs on the hub**, so it says what the hub can reach. It sends a fixed sentence and nothing of any book;
  to someone else's computer only where allowed, or after a yes to that one test.
- **A hub from before says so.** It refuses the request by name, which the computer tells as `HubTooOld`; the
  computer asks `ai` first, so such a hub is never sent a key, and the Hubs panel shows only the pages the hub answers.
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
- Whole libraries are still restored into a new folder on a computer, not on the hub; a book is put back on the hub.
- A library made from a computer is kept at once, without restarting the hub; one set aside stays out at the next
  start, until it is kept again.

## Alternatives considered

- **Syncing `config.json` to the hub**: every setting at once, commands and paths among them, with no check per field.
- **A shell for the owner's computers**: undoes ADR 0012.
- **Confirming on the hub**: the person would need the shell this avoids.
