"""step2_bad.py <run_dir>: the seconds of an offscreen steering run in which part of the eye image was outside the game's clip or at the clear colour (docs\SLICE_STEP2.md)"""
import re
import sys

field = 0
t = None
for line in open(sys.argv[1] + '/stderr.txt', errors='replace'):
    m = re.search(r'\[skyo-vr\] t=(\d+)s', line)
    if m:
        t = int(m.group(1))
    m = re.search(r'last mesh field (\d+)', line)
    if m:
        field = int(m.group(1))
    if '  steer:' in line and field > 6000:
        m = re.search(r'NOT COVERED.*?mean ([\d.]+)% p95 ([\d.]+)% max ([\d.]+)%, frames >1% (\d+)', line)
        if m and float(m.group(3)) > 1.0:
            mode = re.search(r'camera mode (\d+)', line).group(1)
            st = re.search(r'on (\d+)/(\d+) fields \(stale head (\d+)', line).groups()
            hd = re.search(r'head now yaw (-?[\d.]+)', line).group(1)
            age = re.search(r'sample age ([\d.]+) ms', line)
            print('t', t, 'field', field, 'mode', mode, 'on/fields/stale', st, 'head', hd, 'mean', m.group(1), 'max', m.group(3), '>1%', m.group(4), 'age', age.group(1) if age else '')
