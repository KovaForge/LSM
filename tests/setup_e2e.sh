#!/usr/bin/env bash
# `lsm setup` against a stand-in reims-ctl: no download, no VM. Checks what the setup screen reads.
#   setup_e2e.sh <lsm binary> <fake reims-ctl>
set -u
lsm=$1 fake=$2
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
export LSM_ROOT=$t/root XDG_DATA_HOME=$t/data XDG_CONFIG_HOME=$t/config REIMS_CTL=$fake LSM_SKIP_SPACE_CHECK=1 LSM_SKIP_KVM_CHECK=1 FAKE_DL_STEP_S=0.01
fails=0
want() { grep -qx -- "$2" "$1" || { echo "FAIL: $1 has no line '$2'"; sed 's/^/  /' "$1"; fails=$((fails+1)); }; }

# 1. A download that fails at 30%, then a retry that continues it and stops at the installer.
FAKE_DL_FAIL_AT=30 "$lsm" setup --accept-license --vm-dir "$t/my vms/mac" >"$t/out1" 2>&1
want "$LSM_ROOT/setup-status" "state=failed"
want "$LSM_ROOT/setup-status" "step=download"
want "$LSM_ROOT/setup-status" "pct=30"
grep -q "^error=.*reims-ctl said: Apple's CDN answered 503" "$LSM_ROOT/setup-status" || { echo "FAIL: no reims-ctl reason in the error"; fails=$((fails+1)); }
"$lsm" setup --accept-license >"$t/out2" 2>&1
want "$LSM_ROOT/setup-status" "state=failed"
want "$LSM_ROOT/setup-status" "step=start-installer"
want "$LSM_ROOT/setup-status" "vm_dir=$t/my vms/mac"
want "$XDG_CONFIG_HOME/lsm/config" "vm-dir = $t/my vms/mac"
grep -q "create lsm-default --dir $t/my vms/mac " "$XDG_DATA_HOME/reims-ctl.calls" || { echo "FAIL: create didn't get --dir"; fails=$((fails+1)); }
[[ $(grep -c '^create ' "$XDG_DATA_HOME/reims-ctl.calls") == 2 ]] || { echo "FAIL: expected two create calls"; fails=$((fails+1)); }
# The retry continued the download: it started at 30, not 0.
grep -q "30% of 19.7 GB" "$t/out2" && ! grep -q " 0% of 19.7 GB" "$t/out2" || { echo "FAIL: the retry didn't continue the download"; fails=$((fails+1)); }

# 2. A third run reuses the VM (no create) and a second setup is refused while one runs.
FAKE_START_S=3 "$lsm" setup --accept-license >"$t/out3" 2>&1 &
p=$!
for _ in $(seq 50); do grep -q '^step=start-installer' "$LSM_ROOT/setup-status" && grep -q '^state=running' "$LSM_ROOT/setup-status" && break; sleep 0.1; done
"$lsm" setup --accept-license >"$t/out4" 2>&1 && { echo "FAIL: a second setup ran"; fails=$((fails+1)); }
grep -q "already running" "$t/out4" || { echo "FAIL: no 'already running'"; cat "$t/out4"; fails=$((fails+1)); }
wait $p
[[ $(grep -c '^create ' "$XDG_DATA_HOME/reims-ctl.calls") == 2 ]] || { echo "FAIL: the existing VM wasn't reused"; fails=$((fails+1)); }
# --vm-dir is refused once macOS exists.
"$lsm" setup --accept-license --vm-dir "$t/elsewhere" >"$t/out5" 2>&1 && { echo "FAIL: --vm-dir moved an existing VM"; fails=$((fails+1)); }

# 3. SIGTERM (the setup screen's Stop) ends the download too.
rm -rf "$XDG_DATA_HOME/reims-ctl" "$XDG_CONFIG_HOME/reims-ctl" "$XDG_CONFIG_HOME/lsm"
FAKE_DL_STEP_S=0.5 setsid "$lsm" setup --accept-license >"$t/out6" 2>&1 &
p=$!
for _ in $(seq 50); do grep -q '^pct=[1-9]' "$LSM_ROOT/setup-status" 2>/dev/null && break; sleep 0.1; done
kill -TERM -- -"$(ps -o pgid= -p $p | tr -d ' ')"
sleep 1
a=$(cat "$XDG_DATA_HOME/reims-ctl/installers/.fake-pct"); sleep 1.2; b=$(cat "$XDG_DATA_HOME/reims-ctl/installers/.fake-pct")
[[ $a == "$b" ]] || { echo "FAIL: the download went on after SIGTERM ($a -> $b)"; fails=$((fails+1)); }

[[ $fails == 0 ]] && echo "setup_e2e: all checks passed" || echo "$fails failure(s)"
[[ $fails == 0 ]]
