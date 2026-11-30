#!/bin/sh
# Mock only the system tools; never suspend the test host.
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cat >"$tmp/busctl" <<'MOCK'
#!/bin/sh
test "$*" = '--system --timeout=2 call org.freedesktop.login1 /org/freedesktop/login1 org.freedesktop.login1.Manager CanSuspend' || exit 2
printf 's "%s"\n' "$TEST_SUSPEND"
MOCK
cat >"$tmp/systemctl" <<'MOCK'
#!/bin/sh
printf '%s\n' "$*" >>"$TEST_LOG"
MOCK
chmod +x "$tmp/busctl" "$tmp/systemctl"
export PATH="$tmp:$PATH" TEST_LOG="$tmp/actions"
export TEST_SUSPEND=yes
sh data/platform suspend
export TEST_SUSPEND=challenge
sh data/platform suspend-idle
export TEST_SUSPEND=no
if sh data/platform suspend; then exit 1; fi
if sh data/platform suspend-idle; then exit 1; fi
export TEST_SUSPEND=na
if sh data/platform suspend; then exit 1; fi
if sh data/platform invalid-operation; then exit 1; fi
test "$(cat "$TEST_LOG")" = "$(printf '%s\n' '--check-inhibitors=yes suspend' '--check-inhibitors=yes suspend')"
echo 'Standard platform authorization preflight: OK'
