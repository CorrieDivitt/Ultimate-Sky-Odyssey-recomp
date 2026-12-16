"""step2_gameplay.py <runA_dir> <runB_dir> [...]  (own code; docs\SLICE_STEP2.md)
Compares the player aircraft's heading / pitch / position (steer.log 'v' lines: A+0xa4, A+0xa0, A+0x30, A+0x40) between runs of the attract demo, aligned on the
first frame whose camera mode is >= 10 (the demo's start time varies from run to run)."""
import re
import statistics
import sys


RX = re.compile(r'v (\d+) (-?\d+) (-?[\d.]+) (-?[\d.]+) ([\d.]+) ([\d.]+) ([\d.]+) ([\d.]+) ([\d.]+) \| (-?[\d.]+) (-?[\d.]+) (-?\d+) (-?\d+)')


def load(p):
    # regex over the whole file: a 'c' line of the first build lost its newline (64-byte buffer), so a 'v' line can follow it on the same line
    d = {}
    for m in RX.finditer(open(p).read()):
        d[int(m.group(1))] = (int(m.group(2)), float(m.group(10)), float(m.group(11)), int(m.group(12)), int(m.group(13)))
    return d


def start(r):
    fl = [f for f in r if r[f][0] >= 10]
    return min(fl) if fl else None


def cmp(an, bn):
    A, B = load(an + '/steer.log'), load(bn + '/steer.log')
    fa, fb = start(A), start(B)
    if fa is None or fb is None:
        print(an, 'vs', bn, ': no demo flight in one of the runs')
        return
    off = fb - fa
    dh, dp, dx, dz = [], [], [], []
    for f in sorted(A):
        g = f + off
        if f >= fa and g in B and A[f][0] >= 10 and B[g][0] >= 10:
            dh.append(abs(A[f][1] - B[g][1])), dp.append(abs(A[f][2] - B[g][2])), dx.append(abs(A[f][3] - B[g][3]) / 32768), dz.append(abs(A[f][4] - B[g][4]) / 32768)
    print('%s vs %s (aligned on the demo start, offset %d frames): n=%d  heading diff max %.4f deg median %.4f | pitch diff max %.4f | position diff max %.3f m (x) %.3f m (z)' % (
        an, bn, off, len(dh), max(dh), statistics.median(dh), max(dp), max(dx), max(dz)))


for i in range(1, len(sys.argv) - 1, 2):
    cmp(sys.argv[i], sys.argv[i + 1])
