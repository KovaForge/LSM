#!/usr/bin/env bash
# Gets this PC ready to run macOS: installs Reims (reims-ctl and its QEMU) from source, with the
# admin password asked in a window instead of a terminal. Run by `lsm prepare` and by the LSM app.
# Safe to run again: it picks up where it stopped, and does nothing once Reims is installed.
#
# Writes $LSM_ROOT/prepare-status (state=running|done|failed, step, text) for the LSM app and
# its output to the terminal, or to $LSM_ROOT/prepare.log when the app started it.
set -euo pipefail

root=${LSM_ROOT:-${XDG_DATA_HOME:-$HOME/.local/share}/lsm}
status=$root/prepare-status
checkout=$root/reims-vgpu
# The Reims commit LSM was tested against. REIMS_REF=master takes the newest instead.
ref=${REIMS_REF:-eadc8b4a0d8b790918fba59dc487578bb18943f3}
repo=${REIMS_REPO:-https://github.com/steelbrain/reims-vgpu}
mkdir -p "$root"

state() { # state step text
    printf 'state=%s\npid=%s\nstep=%s\ntext=%s\n' "$1" "$$" "$2" "$3" > "$status.tmp" && mv "$status.tmp" "$status"
}
step=0 last=
fail() { last=$*; echo "error: $*" >&2; exit 1; }
trap 'rc=$?; [[ $rc == 0 ]] || state failed "$step" "${last:-Stopped}"' EXIT

reims_ctl() {
    local c=${REIMS_CTL:-$HOME/.cargo/bin/reims-ctl}
    [[ -x $c ]] || c=$(command -v reims-ctl || true)
    [[ -n $c ]] && printf '%s\n' "$c"
}

if [[ ${1:-} == --check ]]; then reims_ctl >/dev/null; exit; fi

if reims_ctl >/dev/null; then
    state done 3 "Reims is installed"
    echo "Reims is already installed: $(reims_ctl)"
    exit 0
fi

# Reims refuses to start a VM below Linux 7.2. Say so now, not after a long build.
kernel=$(uname -r)
if [[ ${LSM_SKIP_KERNEL_CHECK:-} != 1 ]]; then
    IFS=. read -r kmaj kmin _ <<< "$kernel"
    kmin=${kmin%%[!0-9]*}
    if (( kmaj < 7 || (kmaj == 7 && kmin < 2) )); then
        step=1; fail "This PC runs Linux $kernel. macOS needs Linux 7.2 or newer. Update the kernel, restart, and open LSM again."
    fi
fi

# Without a terminal, sudo asks through a small window of the LSM app. Reims's installer calls
# plain `sudo`, so a shim first in PATH adds -A.
shim=$(mktemp -d)
trap 'rc=$?; rm -rf -- "$shim"; [[ $rc == 0 ]] || state failed "$step" "${last:-Stopped}"' EXIT
real_sudo=$(command -v sudo || true)
[[ -n $real_sudo || $EUID == 0 ]] || { step=1; fail "sudo is missing. Install it, or run this as root."; }
if [[ ! -t 0 && $EUID != 0 ]]; then
    askpass=${LSM_ASKPASS:-$(command -v lsm-launcher || true)}
    [[ -n $askpass ]] || { step=1; fail "No window to ask for your password. Run lsm prepare in a terminal."; }
    cat > "$shim/askpass" <<EOF
#!/bin/sh
exec "$askpass" --askpass "\$@"
EOF
    cat > "$shim/sudo" <<EOF
#!/bin/sh
exec "$real_sudo" -A "\$@"
EOF
    chmod +x "$shim/askpass" "$shim/sudo"
    export SUDO_ASKPASS=$shim/askpass PATH=$shim:$PATH
fi

# Reims's installer needs git and curl before it can install the rest.
step=1; last="Installing git and curl"; state running 1 "$last"
if ! command -v git >/dev/null || ! command -v curl >/dev/null; then
    . /etc/os-release
    case " ${ID:-} ${ID_LIKE:-} " in
        *" debian "*|*" ubuntu "*) sudo apt-get update && sudo apt-get install -y git curl ca-certificates ;;
        *" fedora "*) sudo dnf install -y git-core curl ca-certificates ;;
        *" arch "*) sudo pacman -S --needed --noconfirm git curl ca-certificates ;;
        *) fail "Install git and curl for ${ID:-this distro}, then try again." ;;
    esac
fi

step=2; last="Downloading Reims"; state running 2 "$last"
if [[ ! -d $checkout/.git ]]; then
    rm -rf -- "$checkout"
    git init -q "$checkout"
    git -C "$checkout" remote add origin "$repo"
fi
git -C "$checkout" fetch --depth 1 origin "$ref"
git -C "$checkout" checkout -q --detach FETCH_HEAD

step=3; last="Building Reims and QEMU. This takes 20 to 60 minutes"; state running 3 "$last"
# --yes installs what it needs through sudo, which the shim above makes a window.
"$checkout/scripts/install-ctl.sh" --yes

reims_ctl >/dev/null || fail "Reims's installer finished, but reims-ctl is not there."
state done 3 "Reims is installed"
echo "Done: $(reims_ctl)"
