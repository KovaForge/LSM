#!/usr/bin/env python3
"""Cold start of the macOS runtime, split into stages.

Stops the VM, starts it with reims-ctl and prints when each stage is reached, in seconds
after `reims-ctl start` was called:
  qmp      QEMU answers on its QMP socket
  banner   the guest's sshd sends its banner through the port forward
  ssh      `ssh true` succeeds
  desktop  the login session runs (Dock and WindowServer up)
  capture  LSMCapture answers "H 1" on its socket
Usage: startup.py [--vm NAME] [--runs N] [--no-stop]
"""
import argparse, json, os, socket, subprocess, sys, time

HOME = os.path.expanduser("~")
KEY = os.path.join(HOME, ".local/share/lsm/guest/id_ed25519")
SSH = ["ssh", "-i", KEY, "-p", "2222", "-F", "/dev/null", "-o", "IdentitiesOnly=yes", "-o", "BatchMode=yes",
       "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null", "-o", "LogLevel=ERROR",
       "-o", "ConnectTimeout=3", "wsm@127.0.0.1"]


def vm_dir(vm):
    out = subprocess.run(["reims-ctl", "show", vm], capture_output=True, text=True).stdout
    for line in out.splitlines():
        if line.strip().startswith("directory"):
            return os.path.expanduser(line.split(None, 1)[1].strip())
    raise SystemExit("no VM " + vm)


def qmp_alive(path):
    try:
        s = socket.socket(socket.AF_UNIX); s.settimeout(0.5); s.connect(path)
        s.recv(4096); s.close(); return True
    except OSError:
        return False


def banner():
    try:
        s = socket.create_connection(("127.0.0.1", 2222), timeout=0.5); s.settimeout(0.5)
        data = s.recv(64); s.close(); return data.startswith(b"SSH-")
    except OSError:
        return False


def ssh(cmd, timeout=10):
    try:
        return subprocess.run(SSH + [cmd], capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        return None


def capture_ready():
    helper = '"$HOME/Library/Application Support/LSM/LSMCapture.app"'
    r = ssh(f'/usr/bin/open -g {helper} >/dev/null 2>&1; for i in 1 2 3 4 5 6 7 8 9 10; do '
            f'[ -S "$HOME/Library/Caches/LSM/capture/socket" ] && break; sleep 0.1; done; '
            f'printf "INPUT 1\\n" | /usr/bin/nc -U -w 1 "$HOME/Library/Caches/LSM/capture/socket" | head -1', 15)
    return r is not None and r.stdout.strip() == "H 1"


def run_once(vm, stop):
    d = vm_dir(vm)
    if stop:
        subprocess.run(["lsm", "disconnect"], capture_output=True)
        t = time.monotonic()
        subprocess.run(["lsm", "stop"], capture_output=True)
        print(f"stop: {time.monotonic() - t:.1f} s", file=sys.stderr)
    t0 = time.monotonic()
    p = subprocess.Popen(["reims-ctl", "start", vm], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    marks = {}
    stages = [("qmp", lambda: qmp_alive(d + "/qmp.sock"), 0.05), ("banner", banner, 0.1),
              ("ssh", lambda: (r := ssh("true", 5)) is not None and r.returncode == 0, 0.2),
              ("desktop", lambda: (r := ssh("pgrep -x Dock >/dev/null && pgrep -x WindowServer >/dev/null", 5)) is not None
               and r.returncode == 0, 0.2),
              ("capture", capture_ready, 0.3)]
    for name, check, step in stages:
        while not check():
            if time.monotonic() - t0 > 600:
                raise SystemExit(f"timeout waiting for {name}")
            time.sleep(step)
        marks[name] = round(time.monotonic() - t0, 2)
        print(f"  {name:8} {marks[name]:6.2f} s", file=sys.stderr)
    return marks


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--vm", default="wsm-default")
    a.add_argument("--runs", type=int, default=1)
    a.add_argument("--no-stop", action="store_true")
    o = a.parse_args()
    results = [run_once(o.vm, not o.no_stop) for _ in range(o.runs)]
    print(json.dumps(results))


if __name__ == "__main__":
    main()
