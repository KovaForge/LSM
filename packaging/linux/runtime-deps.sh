#!/usr/bin/env bash
set -euo pipefail

# These are LSM's client libraries. Reims documents its own runtime dependencies.
# The .deb and .rpm pull these in themselves; this script is for the archive and AppImage.
case ${1:-} in
    ''|--install) ;;
    *) echo 'Usage: bash runtime-deps.sh [--install]' >&2; exit 2 ;;
esac
[[ -r /etc/os-release ]] || { echo 'No /etc/os-release. See INSTALL.md.' >&2; exit 2; }
# Read the fields in a subshell so a hostile os-release can't change this script's variables.
fields=$(
    # shellcheck disable=SC1091
    . /etc/os-release && printf '%s|%s|%s\n' "${ID:-}" "${ID_LIKE:-}" "${VERSION_ID:-0}"
)
IFS='|' read -r id id_like version_id <<< "$fields"
family=
for candidate in $id $id_like; do
    case $candidate in
        debian|ubuntu|fedora|arch) family=$candidate; break ;;
    esac
done
major=${version_id%%.*}
[[ $major =~ ^[0-9]+$ ]] || major=0
# The binary needs glibc 2.34 or newer.
too_old() { echo "$id $version_id is older than LSM supports ($1 or newer). See INSTALL.md." >&2; exit 2; }
case $family in
    debian|ubuntu)
        [[ $id == ubuntu && $major -lt 22 ]] && too_old 'Ubuntu 22.04'
        [[ $id == debian && $major -lt 12 && $version_id != 0 ]] && too_old 'Debian 12'
        update=(apt-get update)
        install=(apt-get install -y --no-install-recommends ca-certificates libstdc++6 openssh-client
            libwayland-client0 libwayland-cursor0 libwayland-egl1 libxkbcommon0 libdecor-0-0
            libx11-6 libx11-xcb1 libxcursor1 libxext6 libxi6 libxfixes3 libxrandr2 libxss1 libxtst6 libegl1 libgl1
            libgtk-4-1 liblz4-1)
        ;;
    fedora)
        [[ $id == fedora && $major -lt 39 ]] && too_old 'Fedora 39'
        update=()
        install=(dnf install -y ca-certificates libstdc++ openssh-clients
            libwayland-client libwayland-cursor libwayland-egl libxkbcommon libdecor
            libX11 libX11-xcb libXcursor libXext libXi libXfixes libXrandr libXScrnSaver libXtst libglvnd-egl libglvnd-glx
            gtk4 lz4-libs)
        ;;
    arch)
        update=()
        install=(pacman -S --needed --noconfirm ca-certificates gcc-libs openssh
            wayland libxkbcommon libdecor libx11 libxcursor libxext libxi libxfixes libxrandr libxss libxtst libglvnd
            gtk4 lz4)
        ;;
    *)
        echo "No client dependency list for ${id:-this distro}. See INSTALL.md." >&2
        exit 2
        ;;
esac
prefix=()
if (( EUID != 0 )); then prefix=(sudo); fi
if [[ ${1:-} == --install ]]; then
    if (( ${#update[@]} )); then "${prefix[@]}" "${update[@]}"; fi
    "${prefix[@]}" "${install[@]}"
else
    if (( ${#update[@]} )); then printf '%s\n' "${prefix[*]:+${prefix[*]} }${update[*]}"; fi
    printf '%s\n' "${prefix[*]:+${prefix[*]} }${install[*]}"
fi
