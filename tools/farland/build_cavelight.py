"""B274 / B276 (docs\\CAVES.md): the daylight under rock, from the player's far land file. Compiles the baker (tools\\farland\\cavelight\\build_cavelight.cpp) and the
two-place correction (fix_cavelight.cpp), own code, with the C++ compiler the installer already has, and runs both.   python build_cavelight.py --ring farland_ring.bin --out cavelight.bin"""
import os, shutil, subprocess, sys, tempfile

here = os.path.dirname(os.path.abspath(__file__))
srcs = [os.path.join(here, 'cavelight', n) for n in ('build_cavelight.cpp', 'fix_cavelight.cpp')]
cxx = next((c for c in (shutil.which(n) for n in ('x86_64-w64-mingw32-clang++', 'clang++', 'g++')) if c), None)
args = sys.argv[1:]
if not all(os.path.isfile(s) for s in srcs):
    sys.exit('the sources of the cave light baker are not there: ' + os.path.dirname(srcs[0]))
if not cxx:
    sys.exit('no C++ compiler found for the cave light baker')
if '--ring' not in args or '--out' not in args:
    sys.exit('usage: build_cavelight.py --ring farland_ring.bin --out cavelight.bin [--jobs N]')
ring = args[args.index('--ring') + 1]
out = args[args.index('--out') + 1]
jobs = ['--jobs', args[args.index('--jobs') + 1]] if '--jobs' in args else []
baked = out + '.bake'
with tempfile.TemporaryDirectory() as tmp:
    exes = []
    for s in srcs:
        exe = os.path.join(tmp, os.path.splitext(os.path.basename(s))[0] + ('.exe' if os.name == 'nt' else ''))
        subprocess.check_call([cxx, '-O3', '-std=c++17', '-static', '-o', exe, s])
        exes.append(exe)
    try:
        rc = subprocess.call([exes[0], '--ring', ring, '--out', baked] + jobs)
        if rc == 0:
            rc = subprocess.call([exes[1], '--ring', ring, '--in', baked, '--out', out] + jobs)
    finally:
        if os.path.exists(baked):
            os.remove(baked)
sys.exit(rc)
