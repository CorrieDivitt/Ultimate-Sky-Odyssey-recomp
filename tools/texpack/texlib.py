"""Shared pieces of tools/texpack: source readers (farland.bin / farobj.bin / IMAGE.AIM), the renderer's texture key, upscalers, BC7 (ctypes), pack reader.
Own code. Uses tools/farland/build_farland.py (GS memory decoder) for the raw object decode.
Nothing here writes outside build\\ ; nothing derived from the disc is committed (build\\ is git-ignored)."""
import ctypes, hashlib, os, struct, sys, zlib
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'farland'))
BUILD = os.path.join(ROOT, 'build')
DLL = os.path.join(BUILD, 'texpack', 'bc7wrap.dll')
_dll = None
def dll():
    global _dll
    if _dll is None:
        _dll = ctypes.CDLL(DLL)
        _dll.skyo_key.restype = ctypes.c_uint64; _dll.skyo_key.argtypes = [ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32]
        _dll.bc7_encode.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_void_p] + [ctypes.c_int] * 5
        _dll.bc7_decode.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_void_p]
    return _dll

def tex_key(w, h, rgba):
    """renderer key (hash version 1) of RGBA8 (h, w, 4) uint8 as the game hands it over (alpha 0..128)"""
    a = np.ascontiguousarray(rgba, np.uint8)
    return int(dll().skyo_key(a.ctypes.data, w, h))

def bc7_encode(rgba255, uber=1, max_part=32, perceptual=0, threads=8):
    a = np.ascontiguousarray(rgba255, np.uint8); h, w = a.shape[:2]
    out = np.empty(((w + 3) // 4) * ((h + 3) // 4) * 16, np.uint8)
    dll().bc7_encode(a.ctypes.data, w, h, out.ctypes.data, uber, max_part, perceptual, threads, 0)
    return out.tobytes()

def bc7_decode(blocks, w, h):
    b = np.frombuffer(blocks, np.uint8).copy(); out = np.empty((h, w, 4), np.uint8)
    dll().bc7_decode(b.ctypes.data, w, h, out.ctypes.data)
    return out

# ------------------------------------------------------------------ sources
class Source:
    """one distinct source texture: rgba (h, w, 4) uint8 as the game has it (alpha 0..128), key, wrap flags, where it came from"""
    __slots__ = ('rgba', 'raw_key', 'wrap', 'refs')

def read_farland(path=os.path.join(BUILD, 'farland', 'farland.bin'), with_usage=True):
    """-> list of dict(w, h, rgba, key, usage) per land texture index (usage = [uses with repeat u, repeat v, clamp u, clamp v] counted over draw groups)"""
    f = open(path, 'rb'); H = f.read(32); assert H[:4] == b'SKFL'
    ver, nch, ntex, alb = struct.unpack_from('<IIII', H, 4)
    T = f.read(16 * ntex); out = []
    mm = np.memmap(path, np.uint8, 'r')
    for i in range(ntex):
        w, h, _, off = struct.unpack_from('<HHIQ', T, 16 * i)
        out.append(dict(w=w, h=h, rgba=np.array(mm[off:off + w * h * 4]).reshape(h, w, 4), usage=[0, 0, 0, 0]))
    D = f.read(104 * nch)
    for c in range(nch):
        e = D[104 * c:104 * c + 104]
        ng, goff = struct.unpack_from('<IQ', e, 92)
        f.seek(goff); g = f.read(20 * ng)
        for k in range(ng):
            t, wr, first, cnt = struct.unpack_from('<IIII', g, 20 * k)
            if t == 0xFFFFFFFF: continue
            u = out[t]['usage']
            u[2 if wr & 1 else 0] += 1; u[3 if wr & 2 else 1] += 1
    for t in out: t['key'] = tex_key(t['w'], t['h'], t['rgba'])
    return out

def read_farobj_textures(path=os.path.join(BUILD, 'farland', 'farobj.bin')):
    f = open(path, 'rb'); H = f.read(48); assert H[:4] == b'SKOB'
    ntex = struct.unpack_from('<I', H, 8)[0]; T = f.read(16 * ntex); mm = np.memmap(path, np.uint8, 'r'); out = []
    for i in range(ntex):
        w, h, aim, off = struct.unpack_from('<HHIQ', T, 16 * i)
        out.append(dict(w=w, h=h, aim=aim, black=np.array(mm[off:off + w * h * 4]).reshape(h, w, 4)))
    return out

def aim_raw(D, E, i):
    """IMAGE.AIM entry -> RGBA exactly as the game's decode gives it (alpha-0 colours kept, unlike build_farobj.aim_tex)"""
    import build_farland as bf
    o, s = E[2 * i], E[2 * i + 1]
    q = o; bb = tr = 0; img = cl = None
    while q + 16 <= o + s:
        lo, hi = struct.unpack_from('<QQ', D, q); q += 16
        nloop = lo & 0x7FFF; flg = (lo >> 58) & 3; nreg = ((lo >> 60) & 0xF) or 16
        if flg == 0:
            for _ in range(nloop * nreg):
                data, reg = struct.unpack_from('<QQ', D, q); q += 16; reg &= 0xFF
                if reg == 0x50: bb = data
                elif reg == 0x52: tr = data
        elif flg == 2:
            psm = (bb >> 56) & 0x3F
            if psm in (0x13, 0x14) and img is None: img = (bb, tr)
            elif psm == 0 and cl is None: cl = (bb, tr)
            q += nloop * 16
        else: q += nloop * 16
    mem = bf.run_gs_upload(D, o, o + s, {})
    b, t = img; psm = (b >> 56) & 0x3F; tbp = (b >> 32) & 0x3FFF; tbw = (b >> 48) & 0x3F
    w = t & 0xFFF; h = (t >> 32) & 0xFFF; cbp = (cl[0] >> 32) & 0x3FFF if cl else 0
    t0 = tbp | (tbw << 14) | (psm << 20) | ((w - 1).bit_length() << 26) | ((h - 1).bit_length() << 30) | (cbp << 37)
    w, h, px = bf.decode_tex(mem, t0)
    return np.ascontiguousarray(px.astype('<u4')).view(np.uint8).reshape(h, w, 4)

def unzp(path):
    d = open(path, 'rb').read(); assert d[:4] == b'ZP00'
    return zlib.decompress(d[8:])

# ------------------------------------------------------------------ image helpers
def box_down(a):
    """2x2 box mean of float (h, w, c) -> (max(1,h/2), max(1,w/2), c); odd or size-1 dims handled by edge replication"""
    h, w = a.shape[:2]
    if h == 1 and w == 1: return a
    if h > 1 and h % 2: a = np.concatenate([a, a[-1:]], 0); h += 1
    if w > 1 and w % 2: a = np.concatenate([a, a[:, -1:]], 1); w += 1
    sy = 2 if h > 1 else 1; sx = 2 if w > 1 else 1
    return a.reshape(h // sy, sy, w // sx, sx, -1).mean((1, 3))

def edge_wrap_flags(rgb):
    """heuristic (docs/TEXTURE_UPSCALE.md section 1): an axis repeats when its opposite edges join as smoothly as neighbouring texels (ratio < 1.6)"""
    a = rgb.astype(np.float32); h, w = a.shape[:2]
    def ratio(x):
        if x.shape[1] < 2: return 9.0
        step = np.abs(np.diff(x, axis=1)).mean() + 1e-3
        return np.abs(x[:, 0] - x[:, -1]).mean() / step
    return ratio(a) < 1.6, ratio(a.transpose(1, 0, 2)) < 1.6

# ------------------------------------------------------------------ pack reader
MAGIC = b'SKTP'
class Pack:
    """docs/TEXPACK.md. attributes: header fields, keys (sorted u64 array), key_entry, entries (list of dict), land (index -> entry or -1), obj"""
    def __init__(self, path):
        self.path = path; f = open(path, 'rb'); self.f = f
        H = f.read(256); assert H[:4] == MAGIC, 'not a texpack'
        (self.version, self.hash_version, self.builder_version, self.n_aim, self.n_entries, self.n_keys, self.n_land, self.n_obj,
         self.off_keys, self.off_entries, self.off_land, self.off_obj, self.off_aim, self.off_data, self.file_size) = struct.unpack_from('<IIIIIIIIQQQQQQQ', H, 4)
        self.source_sha256 = H[96:128].hex(); self.model = H[128:160].split(b'\0')[0].decode(); self.strength = struct.unpack_from('<f', H, 160)[0]
        self.upscale = struct.unpack_from('<I', H, 164)[0]
        f.seek(self.off_keys); kb = f.read(12 * self.n_keys)
        k = np.frombuffer(kb, np.dtype([('k', '<u8'), ('e', '<u4')]))
        self.keys = k['k'].copy(); self.key_entry = k['e'].copy()
        f.seek(self.off_entries); eb = f.read(32 * self.n_entries); self.entries = []
        for i in range(self.n_entries):
            w0, h0, w, h, nm, fl, _, off, size, crc = struct.unpack_from('<HHHHBBHQQI', eb, 32 * i)
            self.entries.append(dict(w0=w0, h0=h0, w=w, h=h, nmips=nm, flags=fl, off=off, size=size, crc=crc))
        f.seek(self.off_land); lb = f.read(12 * self.n_land); self.land = [struct.unpack_from('<QI', lb, 12 * i) for i in range(self.n_land)]
        f.seek(self.off_obj); ob = f.read(12 * self.n_obj); self.obj = [struct.unpack_from('<QI', ob, 12 * i) for i in range(self.n_obj)]
        f.seek(self.off_aim); ab = f.read(12 * self.n_aim); self.aim = [struct.unpack_from('<QI', ab, 12 * i) for i in range(self.n_aim)]
    def lookup(self, key):
        i = int(np.searchsorted(self.keys, np.uint64(key)))
        return int(self.key_entry[i]) if i < len(self.keys) and int(self.keys[i]) == key else -1
    @staticmethod
    def level_dims(w, h, nm):
        return [(max(1, w >> l), max(1, h >> l)) for l in range(nm)]
    def mip_layout(self, e):
        """-> [(w, h, offset in file, size)] for every level (levels are consecutive, each size = ceil(w/4)*ceil(h/4)*16)"""
        out = []; o = e['off']
        for w, h in self.level_dims(e['w'], e['h'], e['nmips']):
            s = ((w + 3) // 4) * ((h + 3) // 4) * 16; out.append((w, h, o, s)); o += s
        return out
    def read_level(self, e, level):
        w, h, o, s = self.mip_layout(e)[level]; self.f.seek(o); return w, h, self.f.read(s)
