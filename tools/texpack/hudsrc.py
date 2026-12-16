"""HUD and menu texture sources for tools/texpack (own code; method of build/inv_hud/up/scripts/inv.py, written again here so the tool does not depend on build\\ scripts).
Decodes every index-image upload of GAGE.AIM, SYSIME.AIM, PT_ED.AIM, MENU0.AIM, MENU1.AIM (EDAT folder of the player's extracted disc) with the CLUT upload next to it,
duplicates removed per file by content (as docs/HUD_UPSCALE.md: 146 textures). Result per texture: RGBA (h, w, 4) uint8, alpha 0..128 as the game hands it to the renderer.
Nothing here writes anything; the pictures are game art and stay under build\\."""
import hashlib, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texlib as tl

FILES = ['GAGE.AIM', 'SYSIME.AIM', 'PT_ED.AIM', 'MENU0.AIM', 'MENU1.AIM']
EDAT = os.path.join(tl.ROOT, 'extracted', 'disc', 'EDAT')

def walk(d):
    """GIF packets of an AIM file -> [(offset, psm, dbp, w, h, data offset, data bytes)] for every IMAGE transfer that follows a BITBLTBUF (0x50) + TRXREG (0x52)"""
    q = np.frombuffer(d, '<u8', len(d) // 16 * 2).reshape(-1, 2); L = []
    for h in np.nonzero((q[:, 1] == 0x50) & ((q[:, 0] >> np.uint64(62)) == 0))[0]:
        bb = int(q[h, 0]); tr = None
        for k in range(1, 8):
            if h + k >= len(q): break
            r = int(q[h + k, 1]); v = int(q[h + k, 0])
            if r == 0x52: tr = v
            if tr is not None and r == 0 and ((v >> 58) & 3) == 2:
                L.append((int(h) * 16, (bb >> 56) & 63, (bb >> 32) & 0x3fff, tr & 0xfff, (tr >> 32) & 0xfff, (int(h) + k + 1) * 16, (v & 0x7fff) * 16)); break
    return L

def decode_file(name, d=None):
    """-> list of dict(file, off, rgba, w, h, psm, tbp, cbp (palette upload block), data (offset, bytes)) in file order, content duplicates removed"""
    if d is None: d = open(os.path.join(EDAT, name), 'rb').read()
    L = walk(d); seen = set(); out = []
    for i, (o, psm, bp, w, h, p, n) in enumerate(L):
        if psm not in (0x13, 0x14, 0x1b) or w * h < 256: continue
        a = np.frombuffer(d, np.uint8, n, p)
        if psm == 0x14: a = np.stack([a & 15, a >> 4], 1).ravel()
        if len(a) < w * h: h = len(a) // w
        if h < 4: continue
        a = a[:w * h].reshape(h, w); c = None
        for j in list(range(i + 1, min(i + 3, len(L)))) + [i - 1]:
            if 0 <= j < len(L) and L[j][1] == 0 and L[j][3] * L[j][4] in (16, 256): c = L[j]; break
        if c:
            pal = np.frombuffer(d, np.uint8, c[6], c[5])[:c[3] * c[4] * 4].reshape(-1, 4)
            if len(pal) == 256:
                ix = np.arange(256); ix = (ix & 0xe7) | ((ix & 8) << 1) | ((ix & 16) >> 1); pal = pal[ix]    # CSM1 CLUT swizzle
            if a.max() >= len(pal): c = None
        if not c:
            pal = np.repeat(np.arange(256, dtype=np.uint8)[:, None], 4, 1).copy(); pal[:, 3] = 128; pal[:, :3] *= (1 if psm == 0x13 else 17)
        px = pal[a]; k = hashlib.md5(px.tobytes()).digest()
        if k in seen: continue
        seen.add(k)
        out.append(dict(file=name, off=o, rgba=np.ascontiguousarray(px), w=w, h=h, psm=psm, tbp=bp, has_pal=bool(c), pal=pal.copy(), idx=a.copy()))
    return out

def load_all():
    out = []
    for f in FILES:
        for t in decode_file(f): t['name'] = '%s:%x' % (f[:-4], t['off']); out.append(t)
    return out

# The about 13 photographs and maps: they take the land method (PBRify V4, strength 0.7) instead of the line-art / game-texture model.
PHOTOS = ['PT_ED:26530', 'PT_ED:306b0', 'PT_ED:3a830', 'PT_ED:449b0', 'PT_ED:4eb30', 'PT_ED:58cb0', 'PT_ED:62e30', 'PT_ED:6cfb0', 'PT_ED:77130',   # nine stage photo strips (128x312)
          'MENU0:2e820', 'MENU0:e9c60', 'MENU1:3a0', 'MENU1:248460']     # title photograph (aeroplane in clouds), old map, weather sky photograph, island map
