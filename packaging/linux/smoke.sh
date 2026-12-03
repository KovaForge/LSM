#!/usr/bin/env bash
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive LC_ALL=C

candidate=${1:?Usage: smoke.sh CANDIDATE_DIRECTORY}
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
(cd -- "$candidate" && sha256sum --strict -c SHA256SUMS)
if ! command -v tar >/dev/null || ! command -v gzip >/dev/null; then
    if command -v dnf >/dev/null; then
        dnf install -y tar gzip
    else
        apt-get update
        apt-get install -y --no-install-recommends tar gzip
    fi
fi
root="$scratch/relocated archive/LSM-linux-x86_64"
mkdir -p "$(dirname -- "$root")"
tar -xzf "$candidate/LSM-linux-x86_64.tar.gz" -C "$(dirname -- "$root")"
bash "$root/runtime-deps.sh" --install
dependencies=$(ldd "$root/bin/lsm")
printf '%s\n' "$dependencies"
[[ $dependencies != *'not found'* && $dependencies != *'libSDL'* ]]
"$root/bin/lsm" --help | grep -F 'Linux Subsystem for macOS'
ssh -V

# Exercise executable discovery and the installed guest assets without a VM.
export HOME="$scratch/home" XDG_DATA_HOME="$scratch/data" XDG_RUNTIME_DIR="$scratch/session"
export REIMS_CTL="$scratch/test-reims-ctl"
unset LSM_ROOT WSM_ROOT LSM_GUEST_DIR WSM_GUEST_DIR
mkdir -p "$HOME" "$XDG_RUNTIME_DIR"
# shellcheck disable=SC2016
printf '#!/bin/sh\ncase "$1" in --version|doctor) exit 0;; *) exit 99;; esac\n' > "$REIMS_CTL"
chmod +x "$REIMS_CTL"
status=0
doctor=$("$root/bin/lsm" doctor) || status=$?
printf '%s\n' "$doctor"
[[ $status == 1 ]] # No KVM or udmabuf in this container.
grep -Fq "ok    reims-ctl ($REIMS_CTL)" <<< "$doctor"
grep -Fq "ok    guest scripts ($root/share/lsm/lsm-guest)" <<< "$doctor"
