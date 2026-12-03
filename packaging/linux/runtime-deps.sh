#!/usr/bin/env bash
set -euo pipefail

# These are LSM's client libraries. Reims documents its own runtime dependencies.
case ${1:-} in
    ''|--install) ;;
    *) echo 'Usage: bash runtime-deps.sh [--install]' >&2; exit 2 ;;
esac
# shellcheck disable=SC1091
source /etc/os-release
case "$ID:$VERSION_ID" in
    ubuntu:24.04|ubuntu:26.04|debian:13)
        update=(apt-get update)
        install=(apt-get install -y --no-install-recommends ca-certificates libstdc++6 openssh-client
            libwayland-client0 libwayland-cursor0 libwayland-egl1 libxkbcommon0 libdecor-0-0
            libx11-6 libxcursor1 libxext6 libxi6 libxfixes3 libxrandr2 libxss1 libxtst6 libegl1 libgl1)
        ;;
    fedora:45)
        update=()
        install=(dnf install -y ca-certificates libstdc++ openssh-clients
            libwayland-client libwayland-cursor libwayland-egl libxkbcommon libdecor
            libX11 libXcursor libXext libXi libXfixes libXrandr libXScrnSaver libXtst libglvnd-egl libglvnd-glx)
        ;;
    *)
        echo "No client dependency list for $ID $VERSION_ID. See INSTALL.md." >&2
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
