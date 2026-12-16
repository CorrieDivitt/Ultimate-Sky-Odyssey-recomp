"""HUD panel check (slice step 3, docs\\HUD_PANEL_BUILD.md): compares the panel image the VR renderer wrote (panel_<field>.ppm = premultiplied colour,
panelA_<field>.ppm = coverage) with PNR's own picture of the same field (frame_<n>.ppm, 1280x896) and writes a sheet.
Usage: python -I tools\\hud_panel_compare.py <dumpdir> <shotsdir> <outdir> <field> [<field> ...]
For every field it tries the PNR frames field-2 .. field+4 and uses the best match (the offset is printed: it should be the same for every field).
Numbers (0..255 per channel, mean absolute difference):
  opaque : pixels with coverage >= 0.98          panel colour vs PNR
  mask   : pixels with coverage > 0.02           |colour - coverage * PNR|  (= panel over PNR vs PNR; translucent pixels show the world below, so this is a loose number)
  noedge : the whole picture except pixels within 3 px of an edge of PNR's picture (text edges, 3D edges)
Own code (MIT-compatible); numpy + PIL only."""
import os, sys
import numpy as np
from PIL import Image, ImageFilter

W, H = 1280, 896


def load_ppm(fn):
    return np.asarray(Image.open(fn).convert('RGB'), dtype=np.float32)


def edge_mask(img, thr=24.0, grow=3):
    g = img.mean(axis=2)
    gx = np.abs(np.diff(g, axis=1, prepend=g[:, :1])); gy = np.abs(np.diff(g, axis=0, prepend=g[:1, :]))
    m = (np.maximum(gx, gy) > thr).astype(np.uint8) * 255
    im = Image.fromarray(m).filter(ImageFilter.MaxFilter(2 * grow + 1))
    return np.asarray(im) > 0


def main(dump, shots, out, fields):
    os.makedirs(out, exist_ok=True)
    for f in fields:
        pc = os.path.join(dump, f'panel_{f}.ppm'); pa = os.path.join(dump, f'panelA_{f}.ppm')
        if not os.path.exists(pc):
            print(f'field {f}: no panel_{f}.ppm'); continue
        C = np.asarray(Image.open(pc).convert('RGB').resize((W, H), Image.BOX), dtype=np.float32)
        A = np.asarray(Image.open(pa).convert('L').resize((W, H), Image.BOX), dtype=np.float32)[..., None] / 255.0
        best = None
        for n in range(f - 2, f + 5):
            sf = os.path.join(shots, f'frame_{n:05d}.ppm')
            if not os.path.exists(sf): continue
            P = load_ppm(sf)
            m = (A[..., 0] > 0.02) if (A[..., 0] > 0.02).mean() < 0.9 else np.ones((H, W), bool)
            d = np.abs(C - A * P).mean(axis=2)[m].mean()
            if best is None or d < best[0]: best = (d, n, P)
        if best is None:
            print(f'field {f}: no PNR frame near it'); continue
        _, n, P = best
        opaque = A[..., 0] >= 0.98
        mask = A[..., 0] > 0.02
        diff_op = np.abs(C - P).mean(axis=2)
        diff_mask = np.abs(C - A * P).mean(axis=2)
        em = edge_mask(P)
        full = A[..., 0] > 0.98
        noedge = (~em)
        print(f'field {f}: best PNR frame {n} (offset {n - f:+d}); coverage mask {mask.mean() * 100:.1f}% of the picture, opaque {opaque.mean() * 100:.1f}%')
        if opaque.any(): print(f'   opaque pixels: mean abs diff {diff_op[opaque].mean():.2f} / 255')
        if (opaque & noedge).any(): print(f'   opaque pixels away from PNR edges (3 px; text, digits and 3D edges excluded): mean abs diff {diff_op[opaque & noedge].mean():.2f} / 255 ({(opaque & noedge).sum()} px)')
        if mask.any(): print(f'   coverage mask: mean abs diff {diff_mask[mask].mean():.2f} / 255  (loose for translucent pixels)')
        if full.mean() > 0.9:
            print(f'   whole picture (panel is opaque): mean abs diff {diff_op.mean():.2f}; outside text/3D edges (3 px) {diff_op[noedge].mean():.2f} / 255 ({noedge.mean() * 100:.0f}% of pixels)')
        # sheet: PNR | panel over checkerboard (premultiplied composite) | |diff| x4
        yy, xx = np.mgrid[0:H, 0:W]
        chk = np.where(((xx // 16) + (yy // 16)) & 1, 200.0, 90.0)[..., None] * np.ones((1, 1, 3), np.float32)
        comp = C + (1 - A) * chk
        dm = np.clip(np.abs(C + (1 - A) * P - P) * 4, 0, 255)
        sheet = np.concatenate([P, comp, dm], axis=1).clip(0, 255).astype(np.uint8)
        Image.fromarray(sheet).resize((sheet.shape[1] // 2, sheet.shape[0] // 2), Image.BOX).save(os.path.join(out, f'sheet_{f}.png'))
        Image.fromarray(comp.clip(0, 255).astype(np.uint8)).save(os.path.join(out, f'panel_{f}_checker.png'))


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], sys.argv[3], [int(x) for x in sys.argv[4:]])
