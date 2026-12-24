# Draws the Mount Fuji wallpaper: dotted shading on near-black with one red sun. Nothing is downloaded.
# Dot = size of one dot in screen pixels. The picture is drawn at the screen's own size so the dots stay sharp.
# -Ascii draws the lock screen version: the same scene made of text characters over a faint layer of dots.
param([int]$Dot = 2, [int]$Width = 1920, [int]$Height = 1200, [switch]$Ascii, [string]$Out)
if (-not $Out) { $Out = Join-Path $PSScriptRoot $(if ($Ascii) { 'Wallpapers\Fuji ASCII.png' } else { 'Wallpapers\Fuji.png' }) }
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
public static class Fuji {
    static double Hash(int x, int y) { unchecked { uint h = (uint)(x * 374761393 + y * 668265263); h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xffffff) / 16777215.0; } }
    static double S(double t) { return t * t * (3 - 2 * t); }
    static double Clamp(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
    static double Step(double a, double b, double v) { return S(Clamp((v - a) / (b - a))); }
    static double Noise(double x, double y) {
        int xi = (int)Math.Floor(x), yi = (int)Math.Floor(y); double fx = S(x - xi), fy = S(y - yi);
        double a = Hash(xi, yi), b = Hash(xi + 1, yi), c = Hash(xi, yi + 1), d = Hash(xi + 1, yi + 1);
        return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy;
    }
    static double Fbm(double x, double y, int o) { double s = 0, a = 0.5, n = 0; for (int i = 0; i < o; i++) { s += a * Noise(x, y); n += a; a *= 0.5; x *= 2.03; y *= 2.03; } return s / n; }
    static int[,] Bayer(int n) { int[,] m = new int[1, 1]; int s = 1; while (s < n) { int[,] r = new int[s * 2, s * 2]; for (int y = 0; y < s; y++) for (int x = 0; x < s; x++) { int v = m[y, x] * 4; r[y, x] = v; r[y, x + s] = v + 2; r[y + s, x] = v + 3; r[y + s, x + s] = v + 1; } m = r; s *= 2; } return m; }

    // Scene units: 640 wide, 400 high.
    const double Px = 236, Summit = 104, Horizon = 296, Lift = 200;
    static double Ridge(double x) {
        double d = Math.Abs(x - Px), L = x < Px ? 148 : 172;
        double e = Math.Max(0, d - 13);
        double y = Horizon + 10 - (Lift + 2) * Math.Exp(-e / L) ;
        y += (Fbm(x * 0.09, 3.3, 4) - 0.5) * (5 + 5 * Clamp(e / 160));
        if (d < 15) y += 2.6 * Math.Cos(d / 15 * Math.PI / 2) + (Noise(x * 0.45, 9) - 0.5) * 2.4;
        return y;
    }
    // white and red strength at one point above the water
    static void Land(double x, double y, out double w, out double r) {
        w = 0; r = 0;
        double top = Ridge(x);
        double sx = x - (Px + 2), sy = y - 122, dist = Math.Sqrt(sx * sx + sy * sy), R = 80;
        if (y < top) {
            double sky = Clamp((y - 60) / (Horizon - 60));
            w = 0.10 * sky * sky * sky + 0.012 * sky;
            double cloud = Fbm(x * 0.012 + 5, y * 0.075, 4);
            w += Step(0.56, 0.80, cloud) * 0.20 * Step(120, 235, y) * (1 - 0.4 * Step(262, 296, y));
            if (dist < R) { r = 1.0 - 0.50 * Clamp((y - (122 - R)) / (1.6 * R)); w = 0; }
            else { double g = Math.Exp(-(dist - R) / 22); r = 0.24 * g; w *= 1 - 0.8 * g; }
            return;
        }
        double span = Math.Max(16, 13 + (y - Summit) * 1.62), u = (x - Px) / span;
        double t = Clamp((Horizon - y) / (Horizon - Summit));
        double warp = (Fbm(x * 0.03, y * 0.03, 3) - 0.5) * 0.16;
        double a = Fbm((u + warp * 0.35) * 6.5 + 20, y * 0.012 + 2, 5), b = Fbm((u + 0.035 + warp * 0.35) * 6.5 + 20, y * 0.012 + 2, 5);
        double light = Clamp(0.46 + (a - b) * 6.2 + 0.26 * u + (Fbm(x * 0.12, y * 0.12, 3) - 0.5) * 0.34);
        double streak = Fbm(u * 13 + 40, y * 0.018, 4);
        double line = Math.Max(0.37, 0.52 + (streak - 0.5) * 0.85);
        double snow = Step(line - 0.05, line + 0.07, t);
        double rock = 0.02 + 0.17 * light * light;
        double ice = 0.20 + 0.80 * light;
        w = rock * (1 - snow) + ice * snow;
        w += 0.16 * Step(0.20, 0.0, t);                       // mist at the foot
        double rim = Step(3.0, 0.0, y - top); w += 0.20 * rim * Step(0.35, 0.8, t);
    }
    static double Trees(double x) {
        double hill = 5 + 9 * Fbm(x * 0.011 + 50, 1, 3) * Step(330, 640, x) * 2.0 + 7 * Step(150, 0, x);
        double tip = 0; for (int k = -1; k <= 1; k++) { double c = Math.Floor(x / 4.2) + k; double cx = (c + 0.5 + (Hash((int)c, 77) - 0.5) * 0.6) * 4.2; double h = 3 + 7 * Hash((int)c, 5); tip = Math.Max(tip, h - Math.Abs(x - cx) * 2.6); }
        return Horizon + 2 - hill - Math.Max(0, tip);
    }
    static void Scene(double x, double y, out double w, out double r) {
        if (y <= Horizon + 2) { if (y > Trees(x)) { w = 0.0; r = 0; return; } Land(x, y, out w, out r); return; }
        double d = y - Horizon - 2, depth = d / (400 - Horizon);
        double wave = (Noise(x * 0.02 + 7, d * 0.55 * (1 - 0.5 * depth)) - 0.5) * (1.5 + 9 * depth);
        double my = Horizon + 2 - d * 2.45, mx = x + wave;
        if (my > Trees(mx)) { w = 0; r = 0; } else Land(mx, Math.Max(2, my), out w, out r);
        double band = Fbm(x * 0.010, d * (0.62 - 0.3 * depth) + 11, 3);
        double line = Noise(3.7, d * 1.15 + 0.6 * Noise(x * 0.015, d * 0.2)); double keep = (0.50 - 0.34 * depth) * (0.35 + 0.65 * Step(0.30, 0.62, line)) * (0.6 + 0.4 * Step(0.35, 0.6, band));
        w *= keep; r *= keep * 1.15;
        w += 0.05 * Step(0.60, 0.8, band) * Step(0.4, 0.7, line) * (1 - depth);
    }
    public static void Draw(string path, int W, int H, int dot) {
        int gw = W / dot, gh = H / dot; double k = 640.0 / gw; int[,] m = Bayer(8);
        int[] bg = { 10, 10, 10 }, mid = { 96, 96, 99 }, hi = { 240, 240, 240 }, red = { 255, 77, 90 }, redLow = { 128, 38, 46 };
        byte[] px = new byte[W * H * 4];
        for (int gy = 0; gy < gh; gy++) for (int gx = 0; gx < gw; gx++) {
            double w, r; Scene((gx + 0.5) * k, (gy + 0.5) * k, out w, out r);
            double th = (m[gy & 7, gx & 7] + 0.5) / 64.0; if (r < 0.5 && w < 0.2) th *= 0.35 + 1.9 * Hash(gx, gy + 500); int[] c = bg;
            if (r > 0.002 && r >= w * 0.6) { if (r >= 0.5) c = (r - 0.5) * 2 > th ? red : redLow; else c = r * 2 > th ? redLow : bg; }
            else { w = Math.Pow(Clamp(w), 1.12); if (w >= 0.42) c = (w - 0.42) / 0.58 > th ? hi : mid; else c = w / 0.42 > th ? mid : bg; }
            double sy = gy * k, sx = gx * k;
            if (c == bg && sy < 235 && sy < Ridge(sx) - 6 && r < 0.05) { double s = Hash(gx + 9000, gy + 100); if (s > 0.99915) c = s > 0.9997 ? hi : mid; }
            for (int yy = 0; yy < dot; yy++) for (int xx = 0; xx < dot; xx++) { int i = ((gy * dot + yy) * W + gx * dot + xx) * 4; px[i] = (byte)c[2]; px[i + 1] = (byte)c[1]; px[i + 2] = (byte)c[0]; px[i + 3] = 255; }
        }
        using (Bitmap bmp = new Bitmap(W, H, PixelFormat.Format32bppArgb)) {
            BitmapData d = bmp.LockBits(new Rectangle(0, 0, W, H), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            Marshal.Copy(px, 0, d.Scan0, px.Length); bmp.UnlockBits(d); bmp.Save(path, ImageFormat.Png);
        }
    }

    // The lock screen version. Each cell gets the character whose ink comes closest to the brightness there.
    const string Ramp = " .,:;-~=+*ox%#8&@MW";
    static bool[][] Atlas(string font, float size, int cw, int ch) {
        bool[][] a = new bool[Ramp.Length][];
        using (Font f = new Font(font, size, FontStyle.Regular, GraphicsUnit.Pixel)) for (int i = 0; i < Ramp.Length; i++) {
            a[i] = new bool[cw * ch];
            using (Bitmap b = new Bitmap(cw, ch, PixelFormat.Format32bppArgb)) using (Graphics g = Graphics.FromImage(b)) {
                g.Clear(Color.Black); g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.AntiAliasGridFit;
                StringFormat sf = StringFormat.GenericTypographic; SizeF m = g.MeasureString("M", f, 100, sf);
                g.DrawString(Ramp[i].ToString(), f, Brushes.White, (float)Math.Round((cw - m.Width) / 2), (float)Math.Round((ch - m.Height) / 2), sf);
                for (int y = 0; y < ch; y++) for (int x = 0; x < cw; x++) a[i][y * cw + x] = b.GetPixel(x, y).R > 107;
            }
        }
        return a;
    }
    static void Put(byte[] px, int W, int H, int x, int y, int[] c) { if (x < 0 || y < 0 || x >= W || y >= H) return; int i = (y * W + x) * 4; px[i] = (byte)c[2]; px[i + 1] = (byte)c[1]; px[i + 2] = (byte)c[0]; px[i + 3] = 255; }
    public static void DrawAscii(string path, int W, int H, int dot) {
        int cw = 4 * dot, ch = 6 * dot; bool[][] at = Atlas("Consolas", 6.5f * dot, cw, ch);
        double[] cov = new double[Ramp.Length]; int[] ord = new int[Ramp.Length];
        for (int i = 0; i < Ramp.Length; i++) { double s = 0; foreach (bool v in at[i]) if (v) s++; cov[i] = s / (cw * ch); ord[i] = i; }
        Array.Sort((double[])cov.Clone(), ord); double top = cov[ord[ord.Length - 1]];
        int[,] m = Bayer(4), m8 = Bayer(8); double k = 640.0 / W; int gw = W / cw, gh = (H + ch - 1) / ch;
        int[] dim = { 66, 66, 69 }, mid = { 118, 118, 122 }, hi = { 240, 240, 240 }, red = { 255, 77, 90 }, redMid = { 170, 50, 60 }, redLow = { 100, 32, 39 }, dotW = { 79, 79, 79 }, dotR = { 101, 32, 36 };
        byte[] px = new byte[W * H * 4]; for (int i = 0; i < px.Length; i += 4) { px[i] = 10; px[i + 1] = 10; px[i + 2] = 10; px[i + 3] = 255; }
        for (int y = 0; y < H; y += dot) for (int x = 0; x < W; x += dot) {   // a faint layer of dots underneath
            double w, r; Scene((x + dot * 0.5) * k, (y + dot * 0.5) * k, out w, out r);
            double th = (m8[(y / dot) & 7, (x / dot) & 7] + 0.5) / 64; if (r < 0.5 && w < 0.2) th *= 0.35 + 1.9 * Hash(x / dot, y / dot + 500);
            int[] c = null; if (r > 0.002 && r >= w * 0.6) { if (r > th) c = dotR; } else if (w * 0.9 > th) c = dotW;
            if (c != null) for (int j = 0; j < dot; j++) for (int i = 0; i < dot; i++) Put(px, W, H, x + i, y + j, c);
        }
        for (int gy = 0; gy < gh; gy++) for (int gx = 0; gx < gw; gx++) {
            double w = 0, r = 0; for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { double a, b; Scene((gx + (i + 0.5) / 4) * cw * k, (gy + (j + 0.5) / 4) * ch * k, out a, out b); w += a / 16; r += b / 16; }
            double th = (m[gy & 3, gx & 3] + 0.5) / 16.0; bool soft = r < 0.4 && w < 0.2; if (soft) th = 0.15 * th + 0.85 * Hash(gx, gy + 500);
            bool isRed = r > 0.002 && r >= w * 0.6; double v = isRed ? r : Math.Pow(Clamp(w), 0.9); int[] c;
            if (isRed) { c = v > 0.42 ? red : (v > 0.13 ? redMid : redLow); v = v > 0.4 ? 0.50 + 0.46 * (v - 0.4) / 0.6 : v * 0.9; }
            else c = v > 0.46 ? hi : (v > 0.15 ? mid : dim);
            double want = v * top; if (soft) want *= 0.55 + 0.9 * Hash(gx + 77, gy + 900);
            int lo = 0; while (lo + 1 < ord.Length && cov[ord[lo + 1]] <= want) lo++;
            int pick = lo; if (lo + 1 < ord.Length) { double f = (want - cov[ord[lo]]) / Math.Max(1e-6, cov[ord[lo + 1]] - cov[ord[lo]]); if (f > th) pick = lo + 1; }
            int idx = ord[pick]; double sx = gx * cw * k, sy = gy * ch * k;
            if (Ramp[idx] == ' ') {   // stars, but none where the clock goes
                double s = Hash(gx + 9000, gy + 100); bool clock = sx > 415 && sy > 80 && sy < 185;
                if (clock || s <= 0.990 || r >= 0.03 || sy >= 235 || sy >= Ridge(sx) - 8) continue;
                idx = Ramp.IndexOf(s > 0.9982 ? '+' : '.'); c = s > 0.9982 ? hi : mid;
            }
            for (int y = 0; y < ch; y++) for (int x = 0; x < cw; x++) if (at[idx][y * cw + x]) Put(px, W, H, gx * cw + x, gy * ch + y, c);
        }
        using (Bitmap bmp = new Bitmap(W, H, PixelFormat.Format32bppArgb)) {
            BitmapData d = bmp.LockBits(new Rectangle(0, 0, W, H), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            Marshal.Copy(px, 0, d.Scan0, px.Length); bmp.UnlockBits(d); bmp.Save(path, ImageFormat.Png);
        }
    }
}
'@
New-Item -ItemType Directory (Split-Path $Out) -Force | Out-Null
if ($Ascii) { [Fuji]::DrawAscii($Out, $Width, $Height, $Dot) } else { [Fuji]::Draw($Out, $Width, $Height, $Dot) }
"Saved $Out"
