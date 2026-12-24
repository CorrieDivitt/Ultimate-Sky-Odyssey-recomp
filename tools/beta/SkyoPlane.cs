// Draws the Swordfish from the player's own disc image into a PNG with a transparent background. Own code; reads EDAT\OBJJ.AMD (model) and EDAT\IMAGEJ.AIM (skin).
using System; using System.IO; using System.Text; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class SkyoPlane {
  // the parts of a new game's Swordfish: always, body 1, wing 2, stabiliser 0, propeller 0, canopy 0, tyres 0 (tables at 0x25F2C0..0x25F4B4 of SLUS_201.34)
  static readonly int[] Parts = { 67,89,90,91,92,100, 25, 42,43,44,45,46, 12,13,16,20,24, 17,18,19,21, 11,15, 14,22,23 };
  static byte[] Sec(FileStream f, long lba, int n) { if (n <= 0 || n > 64 << 20) throw new Exception("disc image is damaged"); var b = new byte[n]; f.Position = lba * 2048; int g = 0, r; while (g < n && (r = f.Read(b, g, n - g)) > 0) g += r; if (g < n) throw new Exception("disc image too short"); return b; }
  static byte[] DiscFile(FileStream f, string path) {
    var pvd = Sec(f, 16, 2048); if (Encoding.ASCII.GetString(pvd, 1, 5) != "CD001") throw new Exception("not a disc image");
    long lba = BitConverter.ToUInt32(pvd, 158); int size = BitConverter.ToInt32(pvd, 166); var seg = path.Split('/');
    for (int s = 0; s < seg.Length; s++) { var d = Sec(f, lba, (size + 2047) / 2048 * 2048); bool ok = false;
      for (int i = 0; i < d.Length; ) { int l = d[i]; if (l == 0) { i = (i / 2048 + 1) * 2048; continue; }
        string n = Encoding.ASCII.GetString(d, i + 33, d[i + 32]).Split(';')[0];
        if (n == seg[s]) { lba = BitConverter.ToUInt32(d, i + 2); size = BitConverter.ToInt32(d, i + 10); ok = true; break; } i += l; }
      if (!ok) throw new Exception("not on the disc: " + path); }
    return Sec(f, lba, size); }
  struct V { public double x, y, z; public V(double a, double b, double c) { x = a; y = b; z = c; }
    public static V operator +(V a, V b) { return new V(a.x + b.x, a.y + b.y, a.z + b.z); } public static V operator -(V a, V b) { return new V(a.x - b.x, a.y - b.y, a.z - b.z); }
    public static V operator *(V a, double s) { return new V(a.x * s, a.y * s, a.z * s); } public double Dot(V b) { return x * b.x + y * b.y + z * b.z; }
    public V Cross(V b) { return new V(y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x); } public V Unit() { double l = Math.Sqrt(Dot(this)); return l > 1e-9 ? this * (1 / l) : this; } }
  class Tri { public V[] p = new V[3], n = new V[3]; public double[] u = new double[3], v = new double[3]; public double[][] c = new double[3][]; public bool tex, glass, disc; }
  static float F(byte[] d, int o) { return BitConverter.ToSingle(d, o); }
  static int I(byte[] d, int o) { return BitConverter.ToInt32(d, o); }
  public static string Info = "";
  public static void Render(string iso, string png, int W, double yaw, double pitch, double roll, double tilt, int SS) {
    byte[] M, A; using (var f = new FileStream(iso, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) { M = DiscFile(f, "EDAT/OBJJ.AMD"); A = DiscFile(f, "EDAT/IMAGEJ.AIM"); }
    // skin: entry 1, 512 x 256, 8 bit + 256 colours (PS2 order)
    int e = I(A, 8); var skin = new double[512 * 256 * 3]; var clear = new bool[512 * 256]; // clear = the empty place of the player's own emblem
    for (int i = 0; i < 131072; i++) { int k = A[e + 0x80 + i]; k = (k & ~0x18) | ((k & 8) << 1) | ((k & 16) >> 1); clear[i] = A[e + 0x200E0 + k * 4 + 3] < 32; for (int c = 0; c < 3; c++) skin[i * 3 + c] = Math.Pow(A[e + 0x200E0 + k * 4 + c] / 255.0, 2.2); }
    // model: slot 1
    int b = 0x57800 + 16; if (I(M, b) != 0x004D5843) throw new Exception("model not recognised");
    int nn = I(M, b + 12), vo = b + I(M, b + 20), no = b + I(M, b + 24), co = b + I(M, b + 32), uo = b + I(M, b + 36), ndo = b + I(M, b + 40), po = b + I(M, b + 44);
    var T = new System.Collections.Generic.List<Tri>();
    double cy = Math.Cos(yaw), sy = Math.Sin(yaw), cp = Math.Cos(pitch), sp = Math.Sin(pitch), cr = Math.Cos(roll), sr = Math.Sin(roll), ct = Math.Cos(tilt), st = Math.Sin(tilt);
    Func<V, V> view = a => { // game: x right, y down, z nose (half a turn about the nose axis gives y up without mirroring), bank about the nose axis, then turn and look down
      double x = -a.x, y = -a.y, z = a.z; double x1 = x * cr - y * sr, y1 = x * sr + y * cr; double x2 = x1 * cy + z * sy, z2 = -x1 * sy + z * cy; double y3 = y1 * cp - z2 * sp; return new V(x2 * ct - y3 * st, x2 * st + y3 * ct, y1 * sp + z2 * cp); };
    foreach (int nd in Parts) {
      var chain = new System.Collections.Generic.List<int>(); int q = ndo + nd * 0x150; while (true) { chain.Add(q + 0x110); if (chain.Count > 32) throw new Exception("model not recognised"); int par = I(M, q + 4); if (par == 0) break; q = b + par; }
      Func<V, bool, V> xf = (a, dir) => { foreach (int m in chain) { double w = dir ? 0 : 1; a = new V(a.x * F(M, m) + a.y * F(M, m + 16) + a.z * F(M, m + 32) + w * F(M, m + 48), a.x * F(M, m + 4) + a.y * F(M, m + 20) + a.z * F(M, m + 36) + w * F(M, m + 52), a.x * F(M, m + 8) + a.y * F(M, m + 24) + a.z * F(M, m + 40) + w * F(M, m + 56)); } return a; };
      int p = b + I(M, po + nd * 4);
      while (true) { int t = BitConverter.ToUInt16(M, p), cnt = BitConverter.ToUInt16(M, p + 2); p += 4; if (cnt == 0) break; int n = (t & 8) != 0 ? 4 : 3;
        for (int i = 0; i < cnt; i++) {
          var ix = new int[4, 4]; for (int k = 0; k < n; k++) { ix[0, k] = BitConverter.ToUInt16(M, p); p += 2; }
          int nc = (t & 2) != 0 ? n : 1, cc = (t & 4) != 0 ? n : 1; // order on the disc: corners, normals, colours, texture places
          for (int k = 0; k < n; k++) { ix[3, k] = BitConverter.ToUInt16(M, p + (nc == 1 ? 0 : 2 * k)); } p += 2 * nc;
          for (int k = 0; k < n; k++) { ix[2, k] = BitConverter.ToUInt16(M, p + (cc == 1 ? 0 : 2 * k)); } p += 2 * cc;
          if ((t & 1) != 0) for (int k = 0; k < n; k++) { ix[1, k] = BitConverter.ToUInt16(M, p); p += 2; }
          for (int h = 0; h < n - 2; h++) { var r = new Tri(); r.tex = (t & 1) != 0; r.glass = nd == 15; r.disc = nd == 19;
            for (int k = 0; k < 3; k++) { int j = k == 0 ? 0 : k + h; int va = vo + 16 * ix[0, j], na = no + 16 * ix[3, j], ca = co + 16 * ix[2, j];
              r.p[k] = view(xf(new V(F(M, va), F(M, va + 4), F(M, va + 8)), false)); r.n[k] = view(xf(new V(F(M, na), F(M, na + 4), F(M, na + 8)), true)).Unit();
              r.c[k] = new double[] { F(M, ca) / 178.5, F(M, ca + 4) / 178.5, F(M, ca + 8) / 178.5, F(M, ca + 12) / 128 };
              if (r.tex) { r.u[k] = F(M, uo + 8 * ix[1, j]); r.v[k] = F(M, uo + 8 * ix[1, j] + 4); } }
            T.Add(r); if (T.Count > 100000) throw new Exception("model not recognised"); } } } }
    if (T.Count == 0) throw new Exception("model not recognised");
    // camera: mild perspective, fitted to the picture
    double D = 26; double x0 = 1e9, x1q = -1e9, y0 = 1e9, y1q = -1e9; foreach (var r in T) for (int k = 0; k < 3; k++) { var a = r.p[k]; double s = D / (D - a.z); a = new V(a.x * s, a.y * s, a.z); r.p[k] = a; x0 = Math.Min(x0, a.x); x1q = Math.Max(x1q, a.x); y0 = Math.Min(y0, a.y); y1q = Math.Max(y1q, a.y); }
    int w2 = W * SS, mg = 8 * SS; double sc = (w2 - 2 * mg) / (x1q - x0); int H = (int)Math.Ceiling(((y1q - y0) * sc + 2 * mg) / SS), h2 = H * SS;
    if (!(sc > 0 && sc < 1e6) || H < W / 8 || H > 2 * W) throw new Exception("model not recognised");
    V L = new V(-0.35, 0.80, 0.55).Unit();
    // shadow map along the light
    V lx = new V(0, 1, 0).Cross(L).Unit(), ly = L.Cross(lx); int SM = 2048; double ss = SM / 17.0; var sh = new float[SM * SM]; for (int i = 0; i < sh.Length; i++) sh[i] = -1e9f;
    foreach (var r in T) if (!r.glass && !r.disc) { var a = new V[3]; for (int k = 0; k < 3; k++) a[k] = new V(r.p[k].Dot(lx) * ss + SM / 2, r.p[k].Dot(ly) * ss + SM / 2, r.p[k].Dot(L)); Fill(a, SM, SM, (i, z, l0, l1, l2) => { if (z > sh[i]) sh[i] = (float)z; }); }
    var zb = new float[w2 * h2]; for (int i = 0; i < zb.Length; i++) zb[i] = -1e9f; var col = new float[w2 * h2 * 4];
    for (int pass = 0; pass < 2; pass++) foreach (var r0 in T) { var r = r0; bool thin = r.glass || r.disc; if (thin != (pass == 1)) continue;
      var a = new V[3]; for (int k = 0; k < 3; k++) a[k] = new V((r.p[k].x - x0) * sc + mg, (y1q - r.p[k].y) * sc + mg, r.p[k].z);
      Fill(a, w2, h2, (i, z, l0, l1, l2) => {
        if (thin ? z <= zb[i] : z < zb[i] - 0.002) return; // equal depth: the later face wins, as in the game
        V n = (r.n[0] * l0 + r.n[1] * l1 + r.n[2] * l2).Unit(); V pos = new V(r.p[0].x * l0 + r.p[1].x * l1 + r.p[2].x * l2, r.p[0].y * l0 + r.p[1].y * l1 + r.p[2].y * l2, z);
        V g = (r.p[1] - r.p[0]).Cross(r.p[2] - r.p[0]); if (g.z < 0) g = g * -1; g = g.Unit(); if (n.Dot(g) < 0) n = n * -1;
        double al = 1; double R = 1, G = 1, B = 1; if (r.tex) { double U = (r.u[0] * l0 + r.u[1] * l1 + r.u[2] * l2) * 512 - .5, Vv = (r.v[0] * l0 + r.v[1] * l1 + r.v[2] * l2) * 256 - .5; int ui = (int)Math.Floor(U), vi = (int)Math.Floor(Vv); if (clear[((int)Math.Round(Vv) & 255) * 512 + ((int)Math.Round(U) & 511)]) return; double fu = U - ui, fv = Vv - vi; var o = new double[3];
          for (int m = 0; m < 4; m++) { int o3 = ((((vi + (m >> 1)) & 255) * 512) + ((ui + (m & 1)) & 511)) * 3; double wt = ((m & 1) == 1 ? fu : 1 - fu) * (m > 1 ? fv : 1 - fv); for (int c = 0; c < 3; c++) o[c] += skin[o3 + c] * wt; } R = o[0]; G = o[1]; B = o[2]; }
        var vc = new double[4]; for (int c = 0; c < 4; c++) vc[c] = r.c[0][c] * l0 + r.c[1][c] * l1 + r.c[2][c] * l2;
        if (r.glass) { R = 0.55; G = 0.75; B = 0.85; al = 0.28; } else if (r.disc) { R = G = B = 0.8; al = Math.Min(1, vc[3]) * 1.2; }
        else { R *= Math.Pow(Math.Max(0, vc[0]), 2.2); G *= Math.Pow(Math.Max(0, vc[1]), 2.2); B *= Math.Pow(Math.Max(0, vc[2]), 2.2); }
        double lit = 0; if (!thin) { V ps = pos + g * 0.05; double gl = Math.Max(0.15, g.Dot(L)), sx = ps.Dot(lx) * ss + SM / 2, sY = ps.Dot(ly) * ss + SM / 2, sz = ps.Dot(L) + 0.02 + 0.02 / gl; int six = (int)sx, siy = (int)sY; for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) { int X = six + dx, Y = siy + dy; if (X < 0 || Y < 0 || X >= SM || Y >= SM || sh[Y * SM + X] <= sz) lit += 0.04; } } else lit = 1;
        double nl = Math.Max(0, n.Dot(L)) * lit, up = n.y * .5 + .5; double sr2 = 1.45 * nl; double kr = sr2 + 0.20 + 0.34 * up, kg = sr2 * .96 + 0.21 + 0.40 * up, kb = sr2 * .86 + 0.21 + 0.52 * up;
        V hv = (L + new V(0, 0, 1)).Unit(); double spec = thin ? 0 : 0.18 * Math.Pow(Math.Max(0, n.Dot(hv)), 40) * lit;
        if (r.disc) { kr = kg = kb = 1; } R = R * kr * .84 + spec; G = G * kg * .84 + spec; B = B * kb * .84 + spec;
        int q4 = i * 4; if (!thin) { zb[i] = (float)z; col[q4] = (float)R; col[q4 + 1] = (float)G; col[q4 + 2] = (float)B; col[q4 + 3] = 1; }
        else { col[q4] = (float)(R * al + col[q4] * (1 - al)); col[q4 + 1] = (float)(G * al + col[q4 + 1] * (1 - al)); col[q4 + 2] = (float)(B * al + col[q4 + 2] * (1 - al)); col[q4 + 3] = (float)(al + col[q4 + 3] * (1 - al)); } }); }
    // average the sub-pixels (premultiplied), back to screen colours
    var px = new byte[W * H * 4]; for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { double R = 0, G = 0, B = 0, Aa = 0; for (int j = 0; j < SS; j++) for (int i = 0; i < SS; i++) { int o = ((y * SS + j) * w2 + x * SS + i) * 4; double k = 1; R += Math.Min(col[o + 3], col[o]) * k; G += Math.Min(col[o + 3], col[o + 1]); B += Math.Min(col[o + 3], col[o + 2]); Aa += col[o + 3]; }
      int d = (y * W + x) * 4; if (Aa <= 0) continue; px[d] = G8(B / Aa); px[d + 1] = G8(G / Aa); px[d + 2] = G8(R / Aa); px[d + 3] = (byte)Math.Round(255 * Aa / (SS * SS)); }
    using (var bm = new Bitmap(W, H, PixelFormat.Format32bppArgb)) { var bd = bm.LockBits(new Rectangle(0, 0, W, H), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb); for (int y = 0; y < H; y++) Marshal.Copy(px, y * W * 4, new IntPtr(bd.Scan0.ToInt64() + y * bd.Stride), W * 4); bm.UnlockBits(bd); bm.Save(png, ImageFormat.Png); }
    Info = W + "x" + H + ", " + T.Count + " triangles"; }
  static byte G8(double v) { v = Math.Pow(Math.Max(0, Math.Min(1, v)), 1 / 2.2); return (byte)Math.Round(v * 255); }
  static void Fill(V[] a, int w, int h, Action<int, double, double, double, double> put) {
    double ar = (a[1].x - a[0].x) * (a[2].y - a[0].y) - (a[2].x - a[0].x) * (a[1].y - a[0].y); if (Math.Abs(ar) < 1e-9) return;
    int xa = Math.Max(0, (int)Math.Floor(Math.Min(a[0].x, Math.Min(a[1].x, a[2].x)))), xb = Math.Min(w - 1, (int)Math.Ceiling(Math.Max(a[0].x, Math.Max(a[1].x, a[2].x)))), ya = Math.Max(0, (int)Math.Floor(Math.Min(a[0].y, Math.Min(a[1].y, a[2].y)))), yb = Math.Min(h - 1, (int)Math.Ceiling(Math.Max(a[0].y, Math.Max(a[1].y, a[2].y))));
    for (int y = ya; y <= yb; y++) for (int x = xa; x <= xb; x++) { double X = x + .5, Y = y + .5; double l1 = ((X - a[0].x) * (a[2].y - a[0].y) - (a[2].x - a[0].x) * (Y - a[0].y)) / ar, l2 = ((a[1].x - a[0].x) * (Y - a[0].y) - (X - a[0].x) * (a[1].y - a[0].y)) / ar, l0 = 1 - l1 - l2; if (l0 < 0 || l1 < 0 || l2 < 0) continue; put(y * w + x, a[0].z * l0 + a[1].z * l1 + a[2].z * l2, l0, l1, l2); } }
}
