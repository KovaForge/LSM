#!/bin/sh
# LSM installer: one file that sets up LSM for the current user, then opens the LSM app, which
# guides the rest (Reims, then macOS). Needs no terminal: double-click it, or run `sh <file>`.
# The LSM files are the archive appended after the __PAYLOAD_BELOW__ line.
set -eu

data=${XDG_DATA_HOME:-$HOME/.local/share}
app=$data/lsm-app
bin=$HOME/.local/bin
log=$data/lsm/installer.log
mkdir -p "$data/lsm"
# Messages go to the terminal when there is one, and always to the log.
if [ -t 2 ]; then exec 3>&2; else exec 3>/dev/null; fi
exec >>"$log" 2>&1

say() { printf '%s\n' "$*" >&3; printf '%s\n' "$*"; }

problem() { # message: tell the person, in a window when we can
    say "LSM could not be installed: $1"
    if command -v zenity >/dev/null 2>&1; then zenity --error --title 'LSM installer' --text "$1" 2>/dev/null || true
    elif command -v kdialog >/dev/null 2>&1; then kdialog --error "$1" 2>/dev/null || true
    elif command -v notify-send >/dev/null 2>&1; then notify-send 'LSM installer' "$1" || true; fi
    exit 1
}

case ${1:-} in
    --uninstall)
        rm -rf -- "$app" "$bin/lsm" "$bin/lsm-launcher" "$data/applications/io.github.janoschbl.LSM.desktop"
        say 'LSM is removed. Your macOS VM stays in ~/.local/share/lsm until you delete it.'
        exit 0 ;;
    ''|--no-launch) ;;
    *) printf 'Usage: sh %s [--no-launch|--uninstall]\n' "$0" >&2; exit 2 ;;
esac

[ "$(uname -m)" = x86_64 ] || problem 'LSM needs an x86-64 PC.'
[ -r /etc/os-release ] || problem 'This Linux has no /etc/os-release.'

say 'Unpacking LSM...'
skip=$(LC_ALL=C grep -a -n -m1 '^__PAYLOAD_BELOW__$' "$0" | cut -d: -f1)
[ -n "$skip" ] || problem 'This installer file is damaged. Download it again.'
stage=$(mktemp -d "$data/lsm-app.XXXXXX")
trap 'rm -rf -- "$stage"' EXIT
tail -n +"$((skip + 1))" "$0" | tar -xz -C "$stage" || problem 'This installer file is damaged. Download it again.'
src=$stage/LSM-linux-x86_64
[ -x "$src/bin/lsm-launcher" ] || problem 'This installer file is damaged. Download it again.'

# The LSM app needs GTK 4 from the distro. Ask for the admin password once, in a window if possible.
if ldd "$src/bin/lsm-launcher" 2>/dev/null | grep -q 'not found' || ! ldd "$src/bin/lsm" >/dev/null 2>&1; then
    say 'Installing the libraries LSM needs. Your password is needed for this.'
    if [ "$(id -u)" = 0 ]; then bash "$src/runtime-deps.sh" --install
    elif [ -t 0 ] && command -v sudo >/dev/null 2>&1; then bash "$src/runtime-deps.sh" --install
    elif command -v pkexec >/dev/null 2>&1; then pkexec bash "$src/runtime-deps.sh" --install
    else problem 'Open a terminal and run: sh '"$0"; fi || problem 'Installing the libraries failed. See '"$log"
fi

rm -rf -- "$app"
mv -- "$src" "$app"
mkdir -p "$bin" "$data/applications" "$data/icons/hicolor/scalable/apps"
ln -sf "$app/bin/lsm" "$bin/lsm"
ln -sf "$app/bin/lsm-launcher" "$bin/lsm-launcher"
cp "$app/share/icons/hicolor/scalable/apps/lsm-mac.svg" "$data/icons/hicolor/scalable/apps/lsm-mac.svg"
# The menu entry uses the full path, so it works even when ~/.local/bin is not in the session's PATH.
sed "s|^Exec=.*|Exec=\"$app/bin/lsm-launcher\" %F|" "$app/share/applications/io.github.janoschbl.LSM.desktop" \
    > "$data/applications/io.github.janoschbl.LSM.desktop"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" 2>/dev/null || true
command -v gtk-update-icon-cache >/dev/null 2>&1 && gtk-update-icon-cache -q -t "$data/icons/hicolor" 2>/dev/null || true

say 'LSM is installed. Opening it...'
case ${1:-} in
    --no-launch) ;;
    *) nohup "$app/bin/lsm-launcher" >/dev/null 2>&1 & ;;
esac
exit 0
__PAYLOAD_BELOW__
