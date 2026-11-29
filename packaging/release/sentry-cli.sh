# shellcheck shell=bash
# What the scripts that upload debug symbols share (#19, #327); sourced, not run.

sentry_cli_version=3.8.2
sentry_cli_sum=c958865f9d4000183509ea21b1f04925d5390de6d8d87386b9e69f2b305070c3

# Whether a Sentry token, organisation and project are given.
sentry_given() {
  [[ -n ${SENTRY_AUTH_TOKEN:-} && -n ${SENTRY_ORG:-} && -n ${SENTRY_PROJECT:-} ]]
}

# Sentry's EU region, where the reports go, and a sentry-cli to reach it with:
# the one on the PATH, or the version above, downloaded into the folder given
# and checked against its sum.
sentry_ready() {
  export SENTRY_URL=https://de.sentry.io/
  command -v sentry-cli >/dev/null && return 0
  curl -fsSL -o "$1/sentry-cli" \
    "https://github.com/getsentry/sentry-cli/releases/download/$sentry_cli_version/sentry-cli-Linux-$(uname -m)"
  # The sum is the x86_64 program's, which is what releases are built on.
  echo "$sentry_cli_sum  $1/sentry-cli" | sha256sum --check --quiet
  chmod +x "$1/sentry-cli"
  PATH="$1:$PATH"
}
