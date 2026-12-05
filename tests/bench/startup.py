#!/usr/bin/env python3
"""Cold start of the macOS runtime, split into stages.

Stops the VM, starts it with reims-ctl and prints when each stage is reached, in seconds
after `reims-ctl start` was called:
  qmp      QEMU answers on its QMP socket
  banner   the guest's sshd sends its banner through the port forward
  ssh      `ssh true` succeeds
  desktop  the login session runs (Dock and WindowServer up)
  capture  LSMCapture answers "H 1" on its socket
With --lsm-open BUNDLE, time the actual LSM command until the host receives a window frame.
Use --no-stop to measure with the VM already running and no LSM window session.
Use --paused with --lsm-open to measure resuming a running VM.
"""
import argparse, json, os, socket, subprocess, sys, tempfile, time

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


def lsm_vm():
    vms = subprocess.check_output(["reims-ctl", "list"], text=True).splitlines()
    names = {line.split()[0] for line in vms if line.strip()}
    return "wsm-default" if "lsm-default" not in names and "wsm-default" in names else "lsm-default"


def qmp_alive(path):
    try:
        with socket.socket(socket.AF_UNIX) as s:
            s.settimeout(0.5)
            s.connect(path)
            return bool(s.recv(4096))
    except OSError:
        return False


def banner():
    try:
        with socket.create_connection(("127.0.0.1", 2222), timeout=0.5) as s:
            return s.recv(64).startswith(b"SSH-")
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


def lsm_status():
    r = subprocess.run(["lsm", "status"], capture_output=True, text=True, timeout=5)
    if r.returncode != 0:
        return None
    return json.loads(r.stdout)


def disconnect():
    subprocess.run(["lsm", "disconnect"], check=True, timeout=10)
    deadline = time.monotonic() + 10
    while lsm_status() is not None:
        if time.monotonic() >= deadline:
            raise SystemExit("LSM session did not disconnect")
        time.sleep(0.05)


def stop_runtime(vm):
    disconnect()
    t = time.monotonic()
    subprocess.run(["lsm", "stop"], check=True, timeout=140)
    if qmp_alive(vm_dir(vm) + "/qmp.sock"):
        raise SystemExit(f"{vm} is still running after lsm stop")
    print(f"stop: {time.monotonic() - t:.1f} s", file=sys.stderr)


def run_once(vm, stop, timeout):
    d = vm_dir(vm)
    if stop:
        stop_runtime(vm)
    t0 = time.monotonic()
    if not qmp_alive(d + "/qmp.sock"):
        subprocess.run(["reims-ctl", "start", vm], check=True, stdout=subprocess.DEVNULL, timeout=timeout)
    marks = {}
    stages = [("qmp", lambda: qmp_alive(d + "/qmp.sock"), 0.05), ("banner", banner, 0.1),
              ("ssh", lambda: (r := ssh("true", 5)) is not None and r.returncode == 0, 0.2),
              ("desktop", lambda: (r := ssh("pgrep -x Dock >/dev/null && pgrep -x WindowServer >/dev/null", 5)) is not None
               and r.returncode == 0, 0.2),
              ("capture", capture_ready, 0.3)]
    for name, check, step in stages:
        while not check():
            if time.monotonic() - t0 > timeout:
                raise SystemExit(f"timeout waiting for {name}")
            time.sleep(step)
        marks[name] = round(time.monotonic() - t0, 2)
        print(f"  {name:8} {marks[name]:6.2f} s", file=sys.stderr)
    return marks


def print_open_log(log):
    size = os.fstat(log.fileno()).st_size
    print(os.pread(log.fileno(), min(size, 4096), max(0, size - 4096)).decode(errors="replace").strip(),
          file=sys.stderr)


def lsm_open(bundle, timeout, verbose):
    """Start a new session and wait for the first frame of the requested app."""
    bundle_key = bundle.casefold()
    with tempfile.TemporaryFile() as log:
        t0 = time.monotonic()
        process = subprocess.Popen(["lsm", "open", bundle], stdout=log, stderr=log)
        marks, status = {}, None
        try:
            while process.poll() is None and time.monotonic() - t0 < timeout:
                status = lsm_status() or status
                if status is not None:
                    elapsed = round(time.monotonic() - t0, 2)
                    marks.setdefault("session", elapsed)
                    transport = status["capture_status"].rpartition(" over ")[2]
                    if status["protocol"] and transport in ("vsock", "SSH") and "capture" not in marks:
                        marks["capture"] = elapsed
                        marks["protocol"] = status["protocol"]
                        marks["transport"] = transport
                    if any(w["bundle"].casefold() == bundle_key and w["kind"] == "window" and w["frames"] > 0
                           for w in status["windows"]):
                        marks["first_frame"] = elapsed
                        if verbose:
                            print_open_log(log)
                        print(json.dumps(marks), file=sys.stderr)
                        return marks
                time.sleep(0.05)
            outcome = f"lsm open exited with {process.returncode}" if process.poll() is not None else f"timeout after {timeout}s"
            print_open_log(log)
            if status is not None:
                print("Last capture status:", status["capture_status"],
                      [w["bundle"] for w in status["windows"]], file=sys.stderr)
            raise SystemExit(f"{outcome} waiting for the first frame of {bundle}; stages: {marks}")
        finally:
            if process.poll() is None:
                try:
                    disconnect()
                    process.wait(timeout=10)
                except (SystemExit, subprocess.SubprocessError):
                    process.terminate()
                    process.wait(timeout=5)


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--vm", help="VM name; defaults to LSM's runtime")
    a.add_argument("--runs", type=int, default=1)
    a.add_argument("--timeout", type=int, default=120, help="seconds allowed per startup")
    a.add_argument("--verbose", action="store_true", help="show the lsm open log even on success")
    mode = a.add_mutually_exclusive_group()
    mode.add_argument("--no-stop", action="store_true")
    mode.add_argument("--paused", action="store_true")
    a.add_argument("--lsm-open", metavar="APP", help="time `lsm open APP` (bundle id) instead, VM stopped first unless --no-stop")
    o = a.parse_args()
    if o.runs < 1 or o.timeout < 1:
        a.error("--runs and --timeout must be positive")
    if o.paused and not o.lsm_open:
        a.error("--paused requires --lsm-open")
    runtime = lsm_vm()
    o.vm = o.vm or runtime
    if o.vm != runtime:
        a.error(f"this benchmark measures LSM's runtime ({runtime}) and its SSH port")
    if o.lsm_open:
        results = []
        for _ in range(o.runs):
            if o.paused:
                subprocess.run(["lsm", "pause"], check=True, timeout=10)
            elif o.no_stop:
                disconnect()
            else:
                stop_runtime(o.vm)
            results.append(lsm_open(o.lsm_open, o.timeout, o.verbose))
        print(json.dumps(results))
        return
    results = [run_once(o.vm, not o.no_stop, o.timeout) for _ in range(o.runs)]
    print(json.dumps(results))


if __name__ == "__main__":
    main()
