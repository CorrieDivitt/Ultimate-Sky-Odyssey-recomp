"""Runs a helper's command so that it never gets in the way of the owner's play session.
  python tools/helper_run.py [--build] [--timeout SECONDS] [--wait SECONDS] -- command args...
tools/play_skyo_vr.ps1 writes build/owner_playing.lock (process ids) while the owner plays. This wrapper
- waits until the owner has finished before it starts anything (at most --wait, default 4 h; exit 76 if still playing),
- runs the command at low priority, muted and with a hidden window (PS2_MUTE=1, PS2_WINDOW_HIDDEN=1),
- stops the command at once when the owner starts playing: exit 75 = run it again later, the result is not valid.
--build: for compiling and other work without the game, the GPU or sound: idle priority. Also stopped (exit 75) when the owner starts playing: its disk load stalls drive F: and freezes their game (2026-12-16)."""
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

K.CreateJobObjectW.restype = wintypes.HANDLE
K.CreateJobObjectW.argtypes = (ctypes.c_void_p, wintypes.LPCWSTR)
K.GetCurrentProcess.restype = wintypes.HANDLE
K.AssignProcessToJobObject.argtypes = (wintypes.HANDLE, wintypes.HANDLE)
K.QueryInformationJobObject.argtypes = (wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD, ctypes.c_void_p)
K.SetInformationJobObject.argtypes = (wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD)
K.TerminateProcess.argtypes = (wintypes.HANDLE, wintypes.UINT)

class PidList(ctypes.Structure):
    _fields_ = [("assigned", wintypes.DWORD), ("count", wintypes.DWORD), ("ids", ctypes.c_size_t * 1024)]

def own_job():
    """Puts this process in a job object, which every process it starts inherits, however deep. taskkill /T isn't enough: Git Bash breaks the
    parent chain, so the game survived and blocked the owner's start (2026-12-16). The job also ends the children when this process is killed."""
    j = K.CreateJobObjectW(None, None)
    if not j: raise ctypes.WinError(ctypes.get_last_error())
    info = (ctypes.c_byte * 144)(); ctypes.c_uint32.from_buffer(info, 16).value = 0x2000   # JOBOBJECT_EXTENDED_LIMIT_INFORMATION, KILL_ON_JOB_CLOSE
    if not K.SetInformationJobObject(j, 9, info, 144): raise ctypes.WinError(ctypes.get_last_error())
    if not K.AssignProcessToJobObject(j, K.GetCurrentProcess()): raise ctypes.WinError(ctypes.get_last_error())
    return j

def stop_job(j):
    for _ in range(50):   # again until only this process is left: a script may start something new in between
        pl = PidList()
        if not K.QueryInformationJobObject(j, 3, ctypes.byref(pl), ctypes.sizeof(pl), None): raise ctypes.WinError(ctypes.get_last_error())
        pids = [pl.ids[i] for i in range(pl.count) if pl.ids[i] != os.getpid()]
        if not pids: return True
        for pid in pids:
            h = K.OpenProcess(1, False, pid)
            if h: K.TerminateProcess(h, 1); K.CloseHandle(h)
        time.sleep(0.1)
    return False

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
        if len(pids) > 1: pids = pids[1:]   # "launcher game": only the game counts; a launcher window can hang on after the game has closed (2026-12-16)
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
    job = own_job()
    p = subprocess.Popen(cmd, env=env, creationflags=flags); t0 = time.time()
    while True:
        try: return p.wait(1)
        except subprocess.TimeoutExpired: pass
        why = 75 if owner_playing() else 124 if o.timeout and time.time() - t0 > o.timeout else 0
        if why:
            print("[helper_run] stopping pid %d: %s" % (p.pid, "the owner started playing" if why == 75 else "timeout"), file=sys.stderr, flush=True)
            if not stop_job(job): print("[helper_run] WARNING: some processes did not stop", file=sys.stderr, flush=True)
            p.wait(); return why

if __name__ == "__main__": sys.exit(main())
