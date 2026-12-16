"""Runs a helper's command so that it never gets in the way of the owner's play session.
  python tools/helper_run.py [--build] [--timeout SECONDS] [--wait SECONDS] -- command args...
tools/play_skyo_vr.ps1 writes build/owner_playing.lock (process ids) while the owner plays. This wrapper
- waits until the owner has finished before it starts anything (at most --wait, default 4 h; exit 76 if still playing),
- runs the command at low priority, muted and with a hidden window (PS2_MUTE=1, PS2_WINDOW_HIDDEN=1),
- stops the command at once when the owner starts playing: exit 75 = run it again later, the result is not valid.
--build: for compiling and other work without the game, the GPU or sound: idle priority, not stopped, but it doesn't start while the owner plays."""
import argparse, ctypes, os, subprocess, sys, time
from ctypes import wintypes

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOCKS = [os.path.join(ROOT, "build", "owner_playing.lock")]
if os.path.basename(os.path.dirname(ROOT)).lower() == "build":   # a git worktree under <project>\build\: the launchers write the lock in the project's own build folder
    LOCKS.append(os.path.join(os.path.dirname(os.path.dirname(ROOT)), "build", "owner_playing.lock"))
K = ctypes.WinDLL("kernel32", use_last_error=True)
K.OpenProcess.restype = wintypes.HANDLE
K.OpenProcess.argtypes = (wintypes.DWORD, wintypes.BOOL, wintypes.DWORD)
K.QueryFullProcessImageNameW.argtypes = (wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD))
K.GetExitCodeProcess.argtypes = (wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD))
K.CloseHandle.argtypes = (wintypes.HANDLE,)

def image(pid):
    h = K.OpenProcess(0x1000, False, pid)
    if not h: return ""
    try:
        code = wintypes.DWORD(); K.GetExitCodeProcess(h, ctypes.byref(code))
        if code.value != 259: return ""
        buf = ctypes.create_unicode_buffer(1024); n = wintypes.DWORD(1024)
        return os.path.basename(buf.value).lower() if K.QueryFullProcessImageNameW(h, 0, buf, ctypes.byref(n)) else ""
    finally: K.CloseHandle(h)

def owner_playing():
    for lock in LOCKS:
        try:
            with open(lock) as f: pids = [int(x) for x in f.read().split()]
        except (OSError, ValueError): continue
        if any(image(p) in ("powershell.exe", "pwsh.exe", "ps2run.exe") for p in pids): return True   # a lock left by a crash is ignored
    return False

def main():
    a = argparse.ArgumentParser(); a.add_argument("--build", action="store_true"); a.add_argument("--timeout", type=float, default=0)
    a.add_argument("--wait", type=float, default=4 * 3600); a.add_argument("cmd", nargs=argparse.REMAINDER); o = a.parse_args()
    cmd = o.cmd[1:] if o.cmd[:1] == ["--"] else o.cmd
    if not cmd: a.error("no command")
    t0 = time.time(); told = False
    while owner_playing():
        if not told: print("[helper_run] the owner is playing: waiting", file=sys.stderr, flush=True); told = True
        if time.time() - t0 > o.wait: return 76
        time.sleep(5)
    env = dict(os.environ); env.setdefault("PS2_MUTE", "1"); env.setdefault("PS2_WINDOW_HIDDEN", "1")
    flags = subprocess.IDLE_PRIORITY_CLASS if o.build else subprocess.BELOW_NORMAL_PRIORITY_CLASS
    p = subprocess.Popen(cmd, env=env, creationflags=flags); t0 = time.time()
    while True:
        try: return p.wait(1)
        except subprocess.TimeoutExpired: pass
        why = 75 if not o.build and owner_playing() else 124 if o.timeout and time.time() - t0 > o.timeout else 0
        if why:
            print("[helper_run] stopping pid %d: %s" % (p.pid, "the owner started playing" if why == 75 else "timeout"), file=sys.stderr, flush=True)
            subprocess.run(["taskkill", "/T", "/F", "/PID", str(p.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            p.wait(); return why

sys.exit(main())
