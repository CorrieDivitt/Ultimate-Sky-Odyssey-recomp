"""step2_summary.py <run_dir> [...]  (own code; docs\SLICE_STEP2.md)
Summarises an offscreen steering run (stderr.txt + frames.txt of build\step2\<tag>): the per-second `steer:` lines while the fake head moves, the image check, the game's frame times."""
import re
import statistics
import sys


def num(rx, s, default=None):
    m = re.search(rx, s)
    return float(m.group(1)) if m else default


def main():
    for d in sys.argv[1:]:
        print('==', d)
        rows = []
        covs = []
        field = 0
        for line in open(d + '/stderr.txt', errors='replace'):
            m = re.search(r'last mesh field (\d+)', line)
            if m:
                field = int(m.group(1))
            if '  steer:' in line:
                m = re.search(r'NOT COVERED.*?mean ([\d.]+)% p95 ([\d.]+)% max ([\d.]+)%, frames >1% (\d+), >5% (\d+) of (\d+)', line)
                if not m:
                    continue
                yawmax = num(r'words yaw mean\|max [\d.]+\|([\d.]+) deg', line, 0)
                head = num(r'head now yaw (-?[\d.]+)', line, 0)
                rows.append({'moving': abs(head) > 1.0 or yawmax > 5, 'field': field, 'mean': float(m.group(1)), 'p95': float(m.group(2)), 'max': float(m.group(3)), 'o1': int(m.group(4)), 'o5': int(m.group(5)),
                             'n': int(m.group(6)), 'yawmax': yawmax, 'lat': num(r'write->first draw mean ([\d.]+)', line, 0)})
            if 'image check' in line and rows:
                m = re.search(r'mean ([\d.]+)% max ([\d.]+)%', line)
                rows[-1]['cov'] = (float(m.group(1)), float(m.group(2)))
        mov = [r for r in rows if r['moving']]
        print('seconds with the head moving:', len(mov), 'of', len(rows))
        if mov:
            tot = sum(r['n'] for r in mov)
            print('  clip-frustum miss (2 eyes): mean of means %.3f%%, worst per-second max %.2f%%, frames >1%%: %d of %d, >5%%: %d' % (
                statistics.mean(r['mean'] for r in mov), max(r['max'] for r in mov), sum(r['o1'] for r in mov), tot, sum(r.get('o5', 0) for r in mov)))
            print('  write->first draw ms (mean of seconds): %.1f' % statistics.mean(r['lat'] for r in mov if r['lat']) if any(r['lat'] for r in mov) else '')
        covm = [r['cov'] for r in mov if 'cov' in r]
        if covm:
            print('  image check, head moving (eye pixels at the clear colour = sky or hole): mean %.2f%%, worst %.2f%% over %d seconds' % (statistics.mean(c[0] for c in covm), max(c[1] for c in covm), len(covm)))
        still = [r['cov'] for r in rows if not r['moving'] and 'cov' in r and r['cov'][0] < 99.0]
        if still:
            print('  image check, head still (flight only): mean %.2f%% over %d seconds' % (statistics.mean(c[0] for c in still), len(still)))
        try:
            ft = [float(l.split()[1]) for l in open(d + '/frames.txt').readlines()[1:]]
            fl = ft[6400:]
            print('  game frames: %d; frame ms mean %.3f p95 %.2f p99 %.2f; over 25 ms: %d (from frame 6400: mean %.3f, p99 %.2f, max %.2f)' % (
                len(ft), statistics.mean(ft), sorted(ft)[int(len(ft) * .95)], sorted(ft)[int(len(ft) * .99)], sum(1 for x in ft if x > 25), statistics.mean(fl) if fl else 0,
                sorted(fl)[int(len(fl) * .99)] if fl else 0, max(fl) if fl else 0))
        except Exception as e:
            print('  frames.txt:', e)


main()
