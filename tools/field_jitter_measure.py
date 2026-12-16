# Measures the vertical offset (in output rows) of each dumped frame relative to the first, by row-profile cross-correlation,
# plus a vertical detail score (mean |row - next row|). Usage: python field_jitter_measure.py <shots dir> <first> <last>
import sys, numpy as np
from PIL import Image
d, a, b = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
def load(f): return np.asarray(Image.open(f"{d}/frame_{f:05d}.ppm").convert("L"), dtype=np.float64)
ref = load(a)
H = ref.shape[0]
def shift(img, ref, maxs=6):
    # column-wise compare over the central region: best integer shift s with img[y] ~ ref[y - s]
    best = None
    y0, y1 = 40, H - 40
    for s in range(-maxs, maxs + 1):
        e = np.mean((img[y0:y1] - ref[y0 - s:y1 - s]) ** 2)
        if best is None or e < best[1]: best = (s, e)
    return best
for f in range(a, b + 1):
    img = load(f)
    s, e = shift(img, ref)
    detail = np.mean(np.abs(np.diff(img, axis=0)))
    pairs = np.mean(np.all(img[0::2] == img[1::2], axis=1))
    print(f"frame {f}: shift vs {a} = {s:+d} rows (mse {e:.2f}), vertical detail {detail:.3f}, identical row pairs {pairs*100:.1f}%")
