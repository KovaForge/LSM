#!/usr/bin/env bash
# Run in the disposable x86-64 Debian 12 builder. Writes the archive, .deb, .rpm,
# AppImage, and SHA256SUMS to the output directory.
set -euo pipefail

out=${1:?Usage: build.sh ABSOLUTE_OUTPUT_DIRECTORY}
: "${GITHUB_SHA:?Set GITHUB_SHA to the LSM commit being built}"
[[ $out == /* && $GITHUB_SHA =~ ^[0-9a-f]{40}$ && $(uname -m) == x86_64 ]] || {
    echo 'Expected an absolute output directory, a full commit SHA, and x86-64.' >&2
    exit 2
}
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export DEBIAN_FRONTEND=noninteractive

# Version: LSM_VERSION, else a vX.Y.Z[-pre] tag being built, else <project version>-dev.<short sha>.
project_version=$(sed -nE 's/^project\(LSM VERSION ([0-9]+\.[0-9]+\.[0-9]+) .*/\1/p' "$root/CMakeLists.txt")
[[ $project_version ]] || { echo 'No project version in CMakeLists.txt.' >&2; exit 2; }
if [[ -z ${LSM_VERSION:-} && ${GITHUB_REF_TYPE:-} == tag && ${GITHUB_REF_NAME:-} == v* ]]; then
    LSM_VERSION=${GITHUB_REF_NAME#v}
fi
version=${LSM_VERSION:-$project_version-dev.${GITHUB_SHA:0:7}}
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z]+(\.[0-9A-Za-z]+)*)?$ ]] || {
    echo "Not a SemVer version without build metadata: $version" >&2
    exit 2
}

apt-get update
apt-get install -y --no-install-recommends ca-certificates curl g++ cmake ninja-build pkg-config \
    libwayland-dev libwayland-bin libxkbcommon-dev libdecor-0-dev \
    libx11-dev libxcursor-dev libxext-dev libxi-dev libxfixes-dev libxrandr-dev libxss-dev libxtst-dev \
    libegl-dev libgl-dev squashfs-tools libgtk-4-dev liblz4-dev

sdl_version=3.4.20
sdl_hash=f3bb06f55bed9557227a700af2ea62e49497ebdf58037732a731a5fb3ef8581f
sdl_archive="$work/SDL3-$sdl_version.tar.gz"
curl --fail --location --retry 3 --silent --show-error --proto '=https' \
    "https://github.com/libsdl-org/SDL/releases/download/release-$sdl_version/SDL3-$sdl_version.tar.gz" \
    --output "$sdl_archive"
printf '%s  %s\n' "$sdl_hash" "$sdl_archive" | sha256sum --strict -c -
tar -xzf "$sdl_archive" -C "$work"
sdl="$work/SDL3-$sdl_version"
cmake -S "$sdl" -B "$work/sdl-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF \
    -DSDL_WAYLAND=ON -DSDL_X11=ON
# SDL can leave a requested driver off when a build dependency is missing.
grep -Fx '#define SDL_VIDEO_DRIVER_WAYLAND 1' "$work/sdl-build/include-config-release/build_config/SDL_build_config.h"
grep -Fx '#define SDL_VIDEO_DRIVER_X11 1' "$work/sdl-build/include-config-release/build_config/SDL_build_config.h"
cmake --build "$work/sdl-build"
cmake --install "$work/sdl-build" --prefix "$work/sdl"

archive=LSM-linux-x86_64
stage="$work/$archive"
cmake -S "$root" -B "$work/lsm-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$work/sdl" -DLSM_BUILD_VERSION="$version" -DLSM_LAUNCHER=ON \
    -DCMAKE_INSTALL_PREFIX=/usr
cmake --build "$work/lsm-build"
ctest --test-dir "$work/lsm-build" --output-on-failure
cmake --install "$work/lsm-build" --prefix "$stage" --strip
# cmake wrote the staging directory into the menu entry. The archive runs from any directory, so
# its entry finds lsm-launcher through PATH; package.sh points the .deb and .rpm entry at /usr/bin.
sed -i 's|^Exec=.*|Exec=lsm-launcher %F|' "$stage/share/applications/io.github.janoschbl.LSM.desktop"
install -Dm644 "$sdl/LICENSE.txt" "$stage/share/licenses/lsm/SDL-LICENSE.txt"
install -m 644 "$root/packaging/linux/INSTALL.md" "$stage/INSTALL.md"
install -m 644 "$root/packaging/linux/runtime-deps.sh" "$stage/runtime-deps.sh"
[[ $("$stage/bin/lsm" --version) == "lsm $version" ]]
[[ $("$stage/bin/lsm-launcher" --version) == "lsm-launcher $version" ]]

{
    printf 'lsm_version=%s\nlsm_commit=%s\n' "$version" "$GITHUB_SHA"
    printf 'sdl_version=%s\nsdl_sha256=%s\n' "$sdl_version" "$sdl_hash"
    printf 'compiler=%s\nlibc=%s\n' "$(g++ -dumpfullversion)" "$(getconf GNU_LIBC_VERSION)"
    printf 'gtk_built_against=%s\ngtk_api=4.6\n' "$(pkg-config --modversion gtk4)"
    printf 'status=alpha, not verified on real hardware outside Omarchy\n'
} > "$stage/BUILDINFO"
mkdir -p "$out"
# Reproducible archive metadata: sorted names, fixed owner, commit time.
mtime=$(git -c safe.directory="$root" -C "$root" log -1 --format=%ct 2>/dev/null || date +%s)
tar --sort=name --owner=0 --group=0 --numeric-owner --mtime="@$mtime" \
    -C "$work" -cf - "$archive" | gzip -n > "$out/$archive.tar.gz"
SOURCE_DATE_EPOCH=$mtime bash "$root/packaging/linux/package.sh" "$stage" "$out" "$version"
(cd -- "$out" && rm -f SHA256SUMS && sha256sum -- * > "$work/SHA256SUMS" && mv "$work/SHA256SUMS" SHA256SUMS)
cat "$out/SHA256SUMS"
