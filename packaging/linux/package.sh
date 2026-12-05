#!/usr/bin/env bash
# Turn the staged install tree into a .deb, an .rpm, and an AppImage.
# Called by build.sh. Downloads pinned tools and checks their SHA-256.
set -euo pipefail

stage=${1:?Usage: package.sh STAGE_DIRECTORY OUTPUT_DIRECTORY VERSION}
out=${2:?Usage: package.sh STAGE_DIRECTORY OUTPUT_DIRECTORY VERSION}
version=${3:?Usage: package.sh STAGE_DIRECTORY OUTPUT_DIRECTORY VERSION}
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
tools=$(mktemp -d)
trap 'rm -rf -- "$tools"' EXIT

fetch() { # url sha256 destination
    curl --fail --location --retry 3 --silent --show-error --proto '=https' "$1" --output "$3"
    printf '%s  %s\n' "$2" "$3" | sha256sum --strict -c -
}

nfpm_version=2.49.0
fetch "https://github.com/goreleaser/nfpm/releases/download/v$nfpm_version/nfpm_${nfpm_version}_Linux_x86_64.tar.gz" \
    2afaa5ffb5e3493402e31e7c67a5a1fb42133e3f66fc315ca0051934125561c7 "$tools/nfpm.tar.gz"
tar -xzf "$tools/nfpm.tar.gz" -C "$tools" nfpm

# The static type2 runtime needs no libfuse2 on the user's machine.
runtime_release=20251108
fetch "https://github.com/AppImage/type2-runtime/releases/download/$runtime_release/runtime-x86_64" \
    2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d "$tools/runtime"

export LSM_PKG_VERSION=${version%%-*} LSM_PKG_PRERELEASE=
if [[ $version == *-* ]]; then LSM_PKG_PRERELEASE=${version#*-}; fi
# Name the files after the SemVer version: GitHub rewrites the "~" that dpkg and rpm use.
# The .deb and .rpm install to /usr, so their menu entry uses the full path.
sed -i 's|^Exec=.*|Exec=/usr/bin/lsm-launcher %F|' "$stage/share/applications/io.github.janoschbl.LSM.desktop"
for target in "deb:lsm_${version}_amd64.deb" "rpm:lsm-$version.x86_64.rpm"; do
    (cd -- "$stage" && "$tools/nfpm" package --config "$here/nfpm.yaml" \
        --packager "${target%%:*}" --target "$out/${target#*:}")
done

appdir="$tools/LSM.AppDir"
mkdir -p "$appdir/usr"
cp -a "$stage/bin" "$stage/share" "$appdir/usr/"
install -Dm644 "$stage/BUILDINFO" "$appdir/usr/share/doc/lsm/BUILDINFO"
# No arguments (a double-click) or files: the LSM app. Anything else: the lsm command, so
# launchers that run "<AppImage> open <app>" keep working.
cat > "$appdir/AppRun" <<'APPRUN'
#!/bin/sh
here=$(dirname "$(readlink -f "$0")")
case ${1-} in
    ''|*.dmg|*.DMG|*.pkg|*.PKG|*.mpkg|*.zip) exec "$here/usr/bin/lsm-launcher" "$@" ;;
esac
exec "$here/usr/bin/lsm" "$@"
APPRUN
chmod 755 "$appdir/AppRun"
cp "$stage/share/icons/hicolor/scalable/apps/lsm-mac.svg" "$appdir/lsm-mac.svg"
ln -s lsm-mac.svg "$appdir/.DirIcon"
# The LSM app's entry. It needs the host's GTK 4 (4.6 or newer).
sed 's/^Exec=.*/Exec=lsm-launcher %F/' "$stage/share/applications/io.github.janoschbl.LSM.desktop" > "$appdir/io.github.janoschbl.LSM.desktop"
image="$out/LSM-$version-x86_64.AppImage"
# mksquashfs takes its timestamps from SOURCE_DATE_EPOCH when build.sh sets it.
mksquashfs "$appdir" "$tools/lsm.squashfs" -root-owned -noappend -no-xattrs -comp zstd -quiet
cat "$tools/runtime" "$tools/lsm.squashfs" > "$image"
chmod 755 "$image"

# The installer for people who do not use a terminal: a shell script with the archive appended.
installer="$out/LSM-Installer-$version-x86_64.run"
cat "$here/installer.sh" "$out/LSM-linux-x86_64.tar.gz" > "$installer"
chmod 755 "$installer"
