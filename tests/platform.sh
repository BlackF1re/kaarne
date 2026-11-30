#!/bin/sh
# Test the standard capability/action contract without invoking systemd.
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cat >"$tmp/busctl" <<'EOF'
#!/bin/sh
test "$*" = '--system --timeout=2 call org.freedesktop.login1 /org/freedesktop/login1 org.freedesktop.login1.Manager CanSuspend' || exit 2
printf 's "%s"\n' "$TEST_SUSPEND"
EOF
cat >"$tmp/systemctl" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >>"$TEST_LOG"
EOF
chmod +x "$tmp/busctl" "$tmp/systemctl"
export PATH="$tmp:$PATH" TEST_LOG="$tmp/actions"
export TEST_SUSPEND=yes
sh data/platform capabilities | grep -Fxq suspend
sh data/platform suspend
test "$(cat "$TEST_LOG")" = suspend
export TEST_SUSPEND=challenge
sh data/platform capabilities | grep -Fxq suspend
export TEST_SUSPEND=no
if sh data/platform capabilities | grep -Fxq suspend; then exit 1; fi
if sh data/platform suspend; then exit 1; fi
test "$(wc -l < "$TEST_LOG")" -eq 1
if sh data/platform invalid-operation; then exit 1; fi
echo 'Standard platform capability contract: OK'
