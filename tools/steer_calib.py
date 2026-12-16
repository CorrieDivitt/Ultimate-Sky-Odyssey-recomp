"""steer_calib.py <steer_log> [a b]   (own code; docs\SLICE_STEP2.md)
Reads the SKYO_VR_STEER_LOG of a run with SKYO_VR_STEER_TEST=calib:<a>,<b> (odd fields steered by the cave words (a, b), even fields not).
For each steered field f it takes M_pre ~ the view matrix of the neighbouring un-steered field (the camera moves <0.01 deg per field in flight) and
fits S = M_pre^T * M_post (3x3, row-vector convention v_view = v_world * M). Then it compares S with the model Sy(a)*Sx(b) for both pitch signs and
prints the residual, so the pitch sign (vr_steer.h kPitchSign) and the order of the two rotations can be read off.
Also prints the translation row (row 3) of the view matrix: 0 = camera-relative world."""
import math
import re
import sys


def mat(vals):
    return [vals[i * 4:(i + 1) * 4] for i in range(4)]


def mul3(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def tr3(a):
    return [[a[j][i] for j in range(3)] for i in range(3)]


def sy(a):
    c, s = math.cos(a), math.sin(a)
    return [[c, 0, -s], [0, 1, 0], [s, 0, c]]


def sx(b, k):
    c, s = math.cos(b), math.sin(b)
    return [[1, 0, 0], [0, c, k * s], [0, -k * s, c]]


def maxdiff(a, b):
    return max(abs(a[i][j] - b[i][j]) for i in range(3) for j in range(3))


def main():
    path = sys.argv[1]
    cams = {}
    for line in open(path):
        if not line.startswith('c '):
            continue
        t = line.split()
        try:
            f = int(t[1])
            a, b = float(t[5]), float(t[7])
            vi = t.index('view')
            v = [float(x) for x in t[vi + 1:vi + 17]]
            if len(v) != 16:
                continue
        except (ValueError, IndexError):
            continue   # a line torn by the other thread's write
        if abs(v[0]) + abs(v[1]) + abs(v[2]) < 0.5 or abs(v[4]) + abs(v[5]) + abs(v[6]) < 0.5:
            continue   # no camera yet (all-zero matrix)
        cams[f] = (a, b, mat(v))
    print('fields with camera words:', len(cams))
    res = {1: [], -1: []}
    order_res = {1: [], -1: []}
    n = 0
    trans = []
    for f, (a, b, m) in sorted(cams.items()):
        if abs(a) + abs(b) < 1e-6:
            continue
        if f - 1 not in cams or f + 1 not in cams:
            continue
        ap, bp, mp = cams[f - 1]
        an, bn, mn = cams[f + 1]
        if abs(ap) + abs(bp) > 1e-6 or abs(an) + abs(bn) > 1e-6:
            continue
        m3 = [r[:3] for r in m[:3]]
        # the pre-matrix: the previous un-steered field (the next one is used as a check of how far the camera moved)
        p3 = [r[:3] for r in mp[:3]]
        n3 = [r[:3] for r in mn[:3]]
        drift = maxdiff(p3, n3)
        if drift > 0.02:
            continue
        s_fit = mul3(tr3(p3), m3)
        trans.append(m[3][:3])
        for k in (1, -1):
            res[k].append(maxdiff(s_fit, mul3(sy(a), sx(b, k))))
            order_res[k].append(maxdiff(s_fit, mul3(sx(b, k), sy(a))))
        n += 1
        if n <= 3:
            print('field', f, 'a', a, 'b', b, 'drift to the next un-steered field', round(drift, 5))
            for r in s_fit:
                print('   S_fit', ['%.4f' % x for x in r])
            for k in (1, -1):
                print('   model Sy*Sx, pitch sign %+d:' % k)
                for r in mul3(sy(a), sx(b, k)):
                    print('      ', ['%.4f' % x for x in r])
    print('usable steered fields:', n)
    for k in (1, -1):
        if res[k]:
            print('pitch sign %+d: Sy*Sx max residual mean %.5f max %.5f | Sx*Sy mean %.5f' % (k, sum(res[k]) / len(res[k]), max(res[k]), sum(order_res[k]) / len(order_res[k])))
    if trans:
        print('view matrix row 3 (translation): min', [round(min(t[i] for t in trans), 5) for i in range(3)], 'max', [round(max(t[i] for t in trans), 5) for i in range(3)])


main()
