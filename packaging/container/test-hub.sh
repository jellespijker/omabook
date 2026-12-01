#!/bin/bash
# The hub's image tested whole (#195), with docker, as CI does it:
#
#   packaging/container/test-hub.sh [--start-only] <image>
#
# A hub starts from <image> with the person's public key given. A computer, the
# same image's omabook in another container, links to it over ssh
# (`omabook hub add`) and syncs a library with it; the hub takes a moment
# snapshot before the sync that changes a book, and that book's details are
# restored from it on the hub and synced back. Along the way: the person's key
# and the computer's key run nothing but the hub's commands, an observer's key
# nothing but the report (#335), the healthcheck's
# `omabook hub status` answers, and the hub runs as omabook, not root. No other
# program opens a library it keeps, and its container made anew, after a stop
# or a kill, starts at the first try.
# --start-only stops after the hub answers (for an image of another
# architecture than the runner's tests in full).
#
# Everything it makes is named omabook-hub-test-<pid> and removed at the end.
set -euo pipefail

start_only=0
if [[ ${1:-} == --start-only ]]; then
    start_only=1
    shift
fi
image=${1:?usage: test-hub.sh [--start-only] <image>}
name=omabook-hub-test-$$
hub=$name-hub
failures=0

say() { echo "== $*"; }
fail() {
    echo "FAIL: $*" >&2
    failures=$((failures + 1))
}
cleanup() {
    if ((failures > 0)) || [[ ${keep_logs:-0} == 1 ]]; then
        echo "--- the hub's log" >&2
        docker logs "$hub" >&2 || true
    fi
    [[ ${keep_hub:-0} == 1 ]] && return
    docker rm -f "$hub" >/dev/null 2>&1 || true
    docker volume rm -f "$name-state" "$name-libraries" "$name-destinations" "$name-computer" "$name-keys" >/dev/null 2>&1 || true
    docker network rm "$name" >/dev/null 2>&1 || true
}
trap cleanup EXIT

docker network create "$name" >/dev/null

# The computer: a shell in the image as root, its home a volume of its own, so
# it is no hub (the hub's state isn't its own) and keeps what it made between
# the steps.
computer() {
    docker run --rm -i --network "$name" --hostname ci-computer --user root --entrypoint bash -v "$name-computer:/root" \
        -e HOME=/root -e QT_QPA_PLATFORM=offscreen -e LANG=C.UTF-8 "$image" -c "$1"
}
# The hub's own user, in the hub's container.
on_hub() { docker exec -i "$hub" bash -c "$1"; }
# Until its daemon answers, as the healthcheck asks it.
wait_for_hub() {
    local _
    for _ in $(seq 60); do
        if on_hub 'omabook hub status' >/dev/null 2>&1; then
            return 0
        fi
        if [[ $(docker inspect -f '{{.State.Running}}' "$hub") != true ]]; then
            fail "the hub stopped"
            exit 1
        fi
        sleep 1
    done
    fail "the hub's daemon doesn't answer"
    exit 1
}

say "the person's ssh key, on the computer"
computer 'set -e
mkdir -p ~/.ssh && chmod 700 ~/.ssh
ssh-keygen -q -t ed25519 -N "" -C person -f ~/.ssh/id_ed25519
cat > ~/.ssh/config <<EOF
Host hub
    HostName hub
    Port 2222
    User omabook
    StrictHostKeyChecking accept-new
    BatchMode yes
EOF'
person_key=$(computer 'cat ~/.ssh/id_ed25519.pub')

say "the hub starts from $image"
start_hub() {
    docker run -d --name "$hub" --hostname omabook-hub --network "$name" --network-alias hub \
        -e OMABOOK_HUB_KEYS="$person_key" \
        -v "$name-state:/var/lib/omabook-hub" -v "$name-libraries:/libraries" -v "$name-destinations:/destinations" \
        -v "$name-keys:/keys:ro" \
        "$image" >/dev/null
    wait_for_hub
}
start_hub
on_hub 'omabook hub status' || fail "the hub's status doesn't answer"
[[ $(on_hub 'id -un') == omabook ]] || fail "the hub doesn't run as omabook"
on_hub 'pgrep -u omabook -x sshd >/dev/null' || fail "sshd isn't running as omabook"
computer 'ssh-keyscan -p 2222 hub 2>/dev/null | grep -q ssh-ed25519' || fail "sshd doesn't answer on 2222"
if ((start_only)); then
    ((failures == 0)) && say "the hub started and answers"
    exit "$((failures > 0))"
fi

say "the person's key opens no shell"
if computer 'ssh hub id' 2>/dev/null; then fail "the person's key ran a command"; fi
if computer 'ssh -tt hub' </dev/null >/dev/null 2>&1; then fail "the person's key opened a terminal"; fi

say "nor does a key in authorized_keys without a forced command: the account's shell is the gate"
on_hub "mkdir -p ~/.ssh && printf '%s\n' '$person_key' > ~/.ssh/authorized_keys"
if computer 'ssh -o IdentitiesOnly=yes -i ~/.ssh/id_ed25519 hub id' 2>/dev/null | grep -q uid=; then
    fail "a bare key in authorized_keys opened a shell"
fi
on_hub 'rm ~/.ssh/authorized_keys'

say "snapshots set up on the hub, and a second disk for them; the hub started again takes them"
on_hub 'omabook snapshot setup --hub' | grep -q "The recovery key" || fail "snapshot setup --hub showed no recovery key"
on_hub 'omabook snapshot destination add disk /destinations/omabook --hub' >/dev/null || fail "no destination on /destinations"
host_key=$(on_hub 'cat ~/ssh/ssh_host_ed25519_key.pub')
docker restart "$hub" >/dev/null
wait_for_hub
[[ $(on_hub 'cat ~/ssh/ssh_host_ed25519_key.pub') == "$host_key" ]] || fail "the ssh host key changed as the hub started again"
on_hub 'omabook hub status' | grep -q "Snapshots aren't set up" && fail "the hub doesn't take the snapshots set up"

say "a library on the computer, its person, and the link to the hub"
computer 'set -e
mkdir -p /tmp/work
printf "Call me Ishmael.\n" > "/tmp/work/Sea Story - Ann Sailor.txt"
omabook add "/tmp/work/Sea Story - Ann Sailor.txt" >/dev/null
omabook identity >/dev/null
omabook hub add hub --name ci-computer'
on_hub 'omabook hub computers' | grep -q ci-computer || fail "the hub doesn't list the computer"
on_hub "grep -c 'restrict,command=' ~/.ssh/authorized_keys" | grep -qx 1 || fail "the computer's key isn't a forced command's"

say "the computer's key runs the session and nothing else"
if computer 'ssh -i ~/.local/share/omabook/hubs/key -o IdentitiesOnly=yes hub id' | grep -q uid=; then
    fail "the computer's key ran id"
fi

say "the first sync"
computer 'omabook hub sync' || fail "the first sync failed"
computer 'omabook hub status hub' | grep -q "1 books" || fail "the hub doesn't keep the book"

say "the book renamed, and synced: the hub takes a moment snapshot first"
computer 'omabook set 1 --title "Renamed Story" >/dev/null && omabook hub sync' || fail "the second sync failed"
computer 'omabook hub status hub' | grep -q "1 books" || fail "the hub lost the book"

say "the book's details restored on the hub from the snapshot before that sync"
# The newest snapshot, restic lists them oldest first.
snapshot=$(on_hub 'RESTIC_PASSWORD_FILE=~/secrets/snapshots restic -r ~/.local/share/omabook/snapshots snapshots --json' |
    grep -o '"short_id":"[0-9a-f]*"' | tail -1 | cut -d'"' -f4)
[[ -n $snapshot ]] || fail "the hub took no snapshot"
# Asked of the daemon by the hub's own session, as the hub's user.
diff=$(on_hub "omabook hub session" <<<"{\"request\":\"snapshot-diff\",\"library\":\"Books\",\"from\":\"$snapshot\"}")
grep -q '"before":"Sea Story"' <<<"$diff" || fail "the snapshot's diff doesn't show the rename: $diff"
book=$(grep -o '"id":"b:[0-9a-f]*"' <<<"$diff" | head -1 | cut -d'"' -f4)
restored=$(on_hub "omabook hub session" <<<"{\"request\":\"snapshot-restore\",\"library\":\"Books\",\"snapshot\":\"$snapshot\",\"book\":\"$book\",\"parts\":[\"details\"]}")
grep -q '"ok":true' <<<"$restored" || fail "the restore was refused: $restored"

say "synced back: the computer has the title again"
computer 'omabook hub sync >/dev/null && omabook list' | grep -q "Sea Story" || fail "the restored title didn't reach the computer"

say "only the hub opens the library it keeps: not a command in its container, nor in another one"
kept='omabook list --library /libraries/Books 2>&1'
grep -q "kept by the hub" <<<"$(on_hub "$kept" || true)" || fail "a command in the hub's container opened the library"
beside=$(docker run --rm --hostname omabook-hub --entrypoint bash -v "$name-libraries:/libraries" "$image" -c "$kept" || true)
grep -q "kept by the hub" <<<"$beside" || fail "another container opened the library: $beside"

say "the hub's container made anew, as an update does: it lets go as it stops, and starts at the first try"
docker stop "$hub" >/dev/null
held=$(docker run --rm --entrypoint bash -v "$name-libraries:/libraries" "$image" -c 'ls /libraries/*/.omabook-hub.lock 2>/dev/null' || true)
[[ -z $held ]] || fail "the stopped hub left its hold: $held"
docker rm "$hub" >/dev/null
start_hub

say "and after it was killed, its hold left behind"
docker kill "$hub" >/dev/null
docker rm "$hub" >/dev/null
start_hub
computer 'omabook hub status hub' | grep -q "1 books" || fail "the hub made anew doesn't keep the book"

say "an observer, added from the computer, with the hub's host key to pin"
computer 'ssh-keygen -q -t ed25519 -N "" -C house -f ~/observer' || fail "no observer's key made"
added=$(computer 'omabook hub observer add hub "$(cat ~/observer.pub)"') || fail "the observer wasn't added: $added"
host_fingerprint=$(on_hub 'ssh-keygen -l -f ~/ssh/ssh_host_ed25519_key.pub' | cut -d' ' -f2)
grep -qF "$host_fingerprint" <<<"$added" || fail "the hub's host key fingerprint wasn't shown: $added"
on_hub "grep -c 'hub observe --key' ~/.ssh/authorized_keys" | grep -qx 1 || fail "no line for the observer"
on_hub "grep 'hub observe --key' ~/.ssh/authorized_keys" | grep -q '^restrict,command=' || fail "the observer's line isn't restricted"
on_hub "grep 'hub observe --key' ~/.ssh/authorized_keys" | grep -q ' house$' && fail "the key's comment went into authorized_keys"
observer='ssh -i ~/observer -o IdentitiesOnly=yes hub'
report=$(computer "$observer </dev/null") || fail "the observer's key answered no report: $report"
grep -q '"daemon":"running"' <<<"$report" || fail "the report doesn't say the daemon runs: $report"
grep -q '"available":true' <<<"$report" || fail "the report has no reading: $report"
grep -q 'Story' <<<"$report" && fail "a title went to an observer added without them: $report"

say "the observer's key runs the report and nothing else"
for asked in id 'omabook hub session' 'omabook hub observe --key x' sh; do
    refused=$(computer "$observer '$asked' </dev/null" || true)
    grep -q '"only-report"' <<<"$refused" || fail "the observer's key asked for $asked and got: $refused"
done
refused=$(computer "echo '{\"request\":\"status\"}' | $observer" || true)
grep -q '"bad-input"' <<<"$refused" || fail "a request on the observer's input wasn't refused: $refused"
if computer "ssh -tt -i ~/observer -o IdentitiesOnly=yes hub </dev/null 2>&1" | grep -q 'omabook@'; then
    fail "the observer's key opened a terminal"
fi
computer "ssh -i ~/observer -o IdentitiesOnly=yes -W localhost:2222 hub </dev/null 2>/dev/null" | grep -q SSH-2.0 &&
    fail "the observer's key forwarded a port"
for asked in 'omabook hub observer list' "'/usr/bin/omabook' hub observer list"; do
    refused=$(computer "$observer \"$asked\" </dev/null" || true)
    grep -q '"only-report"' <<<"$refused" || fail "the observer's key asked for $asked and got: $refused"
done

say "one observer has two places, taken by the login: a third ask meanwhile is turned away"
# The two hold their input open, which their command waits for.
third=$(computer "(sleep 4 | $observer >/tmp/first) & (sleep 4 | $observer >/tmp/second) & sleep 2
$observer </dev/null; wait" || true)
grep -q '"busy"' <<<"$third" || fail "a third ask of one observer wasn't turned away: $third"
on_hub 'ls /run/omabook-hub/login-*.lock >/dev/null' || fail "the login took no place"
after=$(computer "$observer </dev/null") || fail "the observer's places weren't let go: $after"

say "an observer whose client stops reading holds no connections for long"
connections() { on_hub "pgrep -fc '^sshd-session: omabook@' || true"; }
# Six asks, each of a client stopped once its command is under way, spaced so that its command has ended and
# let its place go before the next. The clients live as long as their container.
computer "for i in 1 2 3 4 5 6; do
    sleep 300 | $observer >/dev/null 2>&1 &
    sleep 1.5; kill -STOP \$! 2>/dev/null; sleep 6
done; sleep 100" >/dev/null 2>&1 &
stalled=$!
sleep 50
held=$(connections)
((held <= 2)) || fail "$held connections of one observer's are held open"
computer 'omabook hub status hub' >/dev/null 2>&1 || fail "the computer can't reach the hub meanwhile"
sleep 62
held=$(connections)
((held == 0)) || fail "$held connections of an observer's are still open after their time"
wait "$stalled" || true

say "the observer's connection runs one command at a time, and is closed with none under way"
# One connection kept open, a command under way over it, and another asked for over it: sshd refuses the second
# there, and ssh opens a connection of its own for it.
over=$(computer "ssh -i ~/observer -o IdentitiesOnly=yes -o ControlPath=/tmp/cm -fMN hub >/dev/null 2>&1
(sleep 4 | ${observer% hub} -o ControlPath=/tmp/cm hub >/tmp/first) & sleep 2
${observer% hub} -o ControlPath=/tmp/cm hub </dev/null 2>&1; wait" || true)
grep -q 'Session open refused by peer' <<<"$over" || fail "sshd takes more than one session a connection: $over"
idle=0
computer 'timeout 90 ssh -i ~/observer -o IdentitiesOnly=yes -N hub </dev/null >/dev/null 2>&1' || idle=$?
[[ $idle != 0 && $idle != 124 ]] || fail "an idle connection wasn't closed (ssh ended with $idle)"

say "a computer whose ssh shares connections still links and syncs"
computer 'cp ~/.ssh/config ~/ssh-config.alone
printf "    ControlMaster auto\n    ControlPath ~/.ssh/cm-%%C\n    ControlPersist 20\n" >> ~/.ssh/config'
shared=$(computer 'omabook hub add hub --name ci-computer >/dev/null && omabook hub sync >/dev/null && omabook hub status hub') ||
    fail "a computer with a shared connection couldn't link and sync: $shared"
grep -q "1 books" <<<"$shared" || fail "the shared connection's sync lost the book: $shared"
# Two at once over the one connection: the second is refused a session there, and ssh opens its own.
twice=$(computer 'ssh -fN hub 2>/dev/null; ssh hub id >/tmp/a 2>&1 & ssh hub id >/tmp/b 2>&1; wait; cat /tmp/a /tmp/b' || true)
[[ $(grep -c "links a computer" <<<"$twice") == 2 ]] || fail "two commands at once didn't both reach the gate: $twice"
computer 'ssh -O exit hub >/dev/null 2>&1; mv ~/ssh-config.alone ~/.ssh/config'

say "a key has one role: the person's and the computer's are no observer's"
if computer 'omabook hub observer add hub "$(cat ~/.ssh/id_ed25519.pub)"' >/dev/null 2>&1; then
    fail "the person's key was added as an observer's"
fi
if computer 'omabook hub observer add hub "$(cat ~/.local/share/omabook/hubs/key.pub)"' >/dev/null 2>&1; then
    fail "the computer's key was added as an observer's"
fi

say "an observer's key given to the container as the person's is left out"
observer_key=$(computer 'cat ~/observer.pub')
docker stop "$hub" >/dev/null
docker rm "$hub" >/dev/null
person_keys=$person_key
person_key=$(printf '%s\n%s' "$person_keys" "$observer_key")
start_hub
person_key=$person_keys
observer_fingerprint=$(computer 'ssh-keygen -l -f ~/observer.pub' | cut -d' ' -f2)
docker logs "$hub" 2>&1 | grep "left out a key that is an observer's" | grep -qF "omabook hub observer remove '$observer_fingerprint'" ||
    fail "the observer's key was taken as the person's, or the hub didn't say how to give it back"
on_hub 'omabook hub observer list' | grep -F "$observer_fingerprint" | grep -q 'by ci-computer' ||
    fail "the hub doesn't list the observer and who added it"
[[ $(on_hub 'grep -c . ~/ssh/admit_keys') == 1 ]] || fail "the gate's keys aren't the person's one"

say "a key put in /keys while the hub runs is the person's, and no observer's"
computer 'ssh-keygen -q -t ed25519 -N "" -C late -f ~/late' || fail "no late key made"
docker run --rm -i --user root --entrypoint bash -v "$name-keys:/keys" "$image" -c 'cat > /keys/late.pub' \
    <<<"$(computer 'cat ~/late.pub')"
if computer 'omabook hub observer add hub "$(cat ~/late.pub)"' >/dev/null 2>&1; then
    fail "a key given in /keys was added as an observer's"
fi

say "a removed observer is no longer let in"
fingerprint=$(computer 'ssh-keygen -l -f ~/observer.pub' | cut -d' ' -f2)
computer "omabook hub observer remove hub '$fingerprint'" >/dev/null || fail "the observer couldn't be removed"
if computer "$observer </dev/null" >/dev/null 2>&1; then fail "a removed observer still got a report"; fi

say "a computer forgotten on the hub is no longer let in, and the observers it added are named"
computer 'ssh-keygen -q -t ed25519 -N "" -C shed -f ~/shed && omabook hub observer add hub "$(cat ~/shed.pub)"' >/dev/null ||
    fail "a second observer wasn't added"
shed=$(computer 'ssh-keygen -l -f ~/shed.pub' | cut -d' ' -f2)
forgot=$(on_hub 'omabook hub forget ci-computer') || fail "the hub couldn't forget the computer"
grep -qF "$shed" <<<"$forgot" || fail "forgetting the computer didn't name its observer: $forgot"
if computer 'omabook hub status hub' >/dev/null 2>&1; then fail "a forgotten computer still reached the hub"; fi

say "the observer left behind is removed on the hub itself"
on_hub "omabook hub observer remove '$shed'" >/dev/null || fail "the hub couldn't remove its observer"
if computer 'ssh -i ~/shed -o IdentitiesOnly=yes hub </dev/null' >/dev/null 2>&1; then
    fail "an observer removed on the hub still got a report"
fi

if ((failures > 0)); then
    exit 1
fi
say "all is well"
