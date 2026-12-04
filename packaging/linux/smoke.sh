#!/usr/bin/env bash
# Check one candidate directory (archive, .deb, .rpm, AppImage, SHA256SUMS) in a
# distro container. Runs as root, needs no KVM, GPU, or FUSE.
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive LC_ALL=C

candidate=$(cd -- "${1:?Usage: smoke.sh CANDIDATE_DIRECTORY}" && pwd -P)
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
(cd -- "$candidate" && sha256sum --strict -c SHA256SUMS)
expect_one() { # glob description
    # shellcheck disable=SC2206 # $1 is a glob on purpose.
    local matches=("$candidate"/$1)
    [[ ${#matches[@]} == 1 && -f ${matches[0]} ]] || { echo "Expected one $2, found: ${matches[*]}" >&2; exit 1; }
    printf '%s\n' "${matches[0]}"
}
deb=$(expect_one 'lsm_*_amd64.deb' .deb)
rpm=$(expect_one 'lsm-*.x86_64.rpm' .rpm)
appimage=$(expect_one 'LSM-*-x86_64.AppImage' AppImage)
version=${appimage##*/LSM-}
version=${version%-x86_64.AppImage}
# Every file in the directory must be covered by SHA256SUMS.
for file in "$candidate"/*; do
    [[ ${file##*/} == SHA256SUMS ]] || grep -Fq "  ${file##*/}" "$candidate/SHA256SUMS"
done

if command -v dnf >/dev/null; then pm=dnf; else pm=apt; fi
if ! command -v tar >/dev/null || ! command -v gzip >/dev/null; then
    if [[ $pm == dnf ]]; then dnf install -y tar gzip; else apt-get update && apt-get install -y --no-install-recommends tar gzip; fi
fi

# Run lsm with an isolated home and a fake reims-ctl, and check what doctor finds.
check_lsm() { # lsm_executable expected_guest_dir
    local lsm=$1 guest=$2 status=0 doctor
    "$lsm" --help | grep -F 'Linux Subsystem for macOS'
    [[ $("$lsm" --version) == "lsm $version" ]]
    local env=(env -u LSM_ROOT -u WSM_ROOT -u LSM_GUEST_DIR -u WSM_GUEST_DIR
        HOME="$scratch/home" XDG_DATA_HOME="$scratch/data" XDG_RUNTIME_DIR="$scratch/session"
        REIMS_CTL="$scratch/test-reims-ctl")
    mkdir -p "$scratch/home" "$scratch/session"
    # shellcheck disable=SC2016
    printf '#!/bin/sh\ncase "$1" in --version|doctor) exit 0;; *) exit 99;; esac\n' > "$scratch/test-reims-ctl"
    chmod +x "$scratch/test-reims-ctl"
    doctor=$("${env[@]}" "$lsm" doctor) || status=$?
    printf '%s\n' "$doctor"
    [[ $status == 1 ]] # No KVM or udmabuf in this container.
    grep -Fq "ok    reims-ctl ($scratch/test-reims-ctl)" <<< "$doctor"
    grep -Fq "ok    guest scripts ($guest)" <<< "$doctor"
    "${env[@]}" "$lsm" desktop com.apple.Safari 'Safari'
    grep -Fq ' open com.apple.Safari' "$scratch/data/applications/lsm-com.apple.Safari.desktop"
    if "${env[@]}" "$lsm" desktop '../escape' 2>/dev/null; then echo 'desktop accepted a path' >&2; exit 1; fi
    rm -rf "$scratch/data"
}

echo '== archive'
root="$scratch/relocated archive/LSM-linux-x86_64"
mkdir -p "$(dirname -- "$root")"
tar -xzf "$candidate/LSM-linux-x86_64.tar.gz" -C "$(dirname -- "$root")"
bash "$root/runtime-deps.sh" --install
dependencies=$(ldd "$root/bin/lsm")
printf '%s\n' "$dependencies"
[[ $dependencies != *'not found'* && $dependencies != *'libSDL'* ]]
ssh -V
check_lsm "$root/bin/lsm" "$root/share/lsm/lsm-guest"

echo '== AppImage (extracted, containers have no FUSE)'
# Downloads lose the executable bit (artifacts and release assets alike), as for users.
install -m 755 "$appimage" "$scratch/lsm.AppImage"
(cd -- "$scratch" && ./lsm.AppImage --appimage-extract >/dev/null)
check_lsm "$scratch/squashfs-root/AppRun" "$scratch/squashfs-root/usr/share/lsm/lsm-guest"
rm -rf "$scratch/squashfs-root"

echo "== native package ($pm)"
if [[ $pm == dnf ]]; then
    dnf install -y "$rpm"
    rpm -V lsm
else
    apt-get install -y "$deb"
    dpkg --verify lsm
fi
[[ $(readlink -f "$(command -v lsm)") == /usr/bin/lsm ]] # Fedora links /usr/sbin to /usr/bin.
check_lsm /usr/bin/lsm /usr/share/lsm/lsm-guest
if [[ $pm == dnf ]]; then dnf remove -y lsm; else apt-get purge -y lsm; fi
[[ ! -e /usr/bin/lsm && ! -e /usr/share/lsm ]]
echo "smoke passed for $version"
