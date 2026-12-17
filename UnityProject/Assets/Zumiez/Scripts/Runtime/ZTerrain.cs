// Zumiez for Unity - the world height field, a 1:1 port of Game/src/terrain.h.
// Loads the ZHM2 heightmap (Chukotka coast export, Tools/map/make_map.py) and rivers.txt, then evaluates the same
// heightAt() as the native engine: organic mainland coast, big island, river channels, trenches, flat beaches and
// fine detail. Unity's world axes match the engine: x east, y up, z north, sea level y = 0.
using System;
using System.Collections.Generic;
using System.Globalization;
using static Zumiez.ZNoise;

namespace Zumiez
{
    public static class ZTerrain
    {
        public const float SeaLevel = 0f;
        public const float Spacing = 2f;                    // metres between vertices at full detail
        public const float MapK = 1f / 13f;                 // world metres per source metre (0.12.0 small world)
        public const float LandV = 0.16f, SeaV = 0.40f;
        public const float CoastX = 0.975f, CoastZ = 0.76f;

        struct RiverSeg { public float ax, az, bx, bz, hw; }
        struct Mouth { public float x, z, dx, dz, hw; }

        static int w, h; static float cell = 20f, x0, z0;
        static float[] m, blur, ocean;
        static readonly List<Mouth> mouths = new List<Mouth>();
        static readonly List<RiverSeg> rsegs = new List<RiverSeg>();
        static List<int>[] rgrid; static int rgW, rgH; static float rgX, rgZ;

        public static bool Loaded => w > 0;

        static float VScale(float v) => v > 0f ? v * LandV : v * SeaV;

        public static bool LoadMap(byte[] p)
        {
            if (p == null || p.Length < 24) return false;
            string magic = System.Text.Encoding.ASCII.GetString(p, 0, 4);
            if (magic != "ZHM1" && magic != "ZHM2") return false;
            float sc = 0.01f; int hdr = 24;
            if (magic == "ZHM2") { if (p.Length < 28) return false; sc = BitConverter.ToSingle(p, 24); hdr = 28; }
            int W = BitConverter.ToInt32(p, 4), H = BitConverter.ToInt32(p, 8);
            float c = BitConverter.ToSingle(p, 12), X0 = BitConverter.ToSingle(p, 16), Z0 = BitConverter.ToSingle(p, 20);
            if (W < 4 || H < 4 || p.Length < hdr + W * H * 2) return false;
            w = W; h = H; cell = c; x0 = X0; z0 = Z0;
            m = new float[w * h];
            for (int k = 0; k < m.Length; ++k) m[k] = BitConverter.ToInt16(p, hdr + k * 2) * sc;
            for (int k = 0; k < m.Length; ++k) if (m[k] > 140f) m[k] = 140f + (m[k] - 140f) * 0.78f;

            // keep only the largest land component (islets sink to shallow sea)
            {
                var comp = new int[w * h]; for (int i = 0; i < comp.Length; ++i) comp[i] = -1;
                var size = new List<int>(); var stack = new Stack<int>();
                for (int s0 = 0; s0 < w * h; ++s0)
                {
                    if (comp[s0] >= 0 || m[s0] <= -3.2f) continue;
                    int id = size.Count; size.Add(0);
                    stack.Push(s0); comp[s0] = id;
                    while (stack.Count > 0)
                    {
                        int q = stack.Pop(); size[id]++;
                        int qi = q % w, qj = q / w;
                        TryPush(qi - 1, qj); TryPush(qi + 1, qj); TryPush(qi, qj - 1); TryPush(qi, qj + 1);
                        void TryPush(int a, int b)
                        {
                            if (a < 0 || b < 0 || a >= w || b >= h) return;
                            int r = b * w + a;
                            if (comp[r] < 0 && m[r] > -3.2f) { comp[r] = id; stack.Push(r); }
                        }
                    }
                }
                int main = 0; for (int i = 1; i < size.Count; ++i) if (size[i] > size[main]) main = i;
                for (int k = 0; k < m.Length; ++k) if (comp[k] >= 0 && comp[k] != main) m[k] = Math.Min(m[k], -4.5f);
            }
            // open-ocean mask, flood filled from the border
            ocean = new float[m.Length];
            {
                var st = new Stack<int>();
                void Push(int i, int j) { int k = j * w + i; if (ocean[k] == 0f && m[k] < -3.2f) { ocean[k] = 1f; st.Push(k); } }
                for (int i = 0; i < w; ++i) { Push(i, 0); Push(i, h - 1); }
                for (int j = 0; j < h; ++j) { Push(0, j); Push(w - 1, j); }
                while (st.Count > 0)
                {
                    int q = st.Pop(), qi = q % w, qj = q / w;
                    if (qi > 0) Push(qi - 1, qj); if (qi < w - 1) Push(qi + 1, qj);
                    if (qj > 0) Push(qi, qj - 1); if (qj < h - 1) Push(qi, qj + 1);
                }
            }
            blur = (float[])m.Clone();
            BoxBlur(blur, 8); BoxBlur(ocean, 14);
            return true;
        }

        static void BoxBlur(float[] g, int R)
        {
            var t = new float[g.Length];
            for (int pass = 0; pass < 2; ++pass)
            {
                for (int j = 0; j < h; ++j)
                {
                    int row = j * w;
                    float s = 0; for (int k = -R; k <= R; ++k) s += g[row + Math.Clamp(k, 0, w - 1)];
                    for (int i = 0; i < w; ++i)
                    {
                        t[row + i] = s / (2 * R + 1);
                        s += g[row + Math.Clamp(i + R + 1, 0, w - 1)] - g[row + Math.Clamp(i - R, 0, w - 1)];
                    }
                }
                for (int i = 0; i < w; ++i)
                {
                    float s = 0; for (int k = -R; k <= R; ++k) s += t[Math.Clamp(k, 0, h - 1) * w + i];
                    for (int j = 0; j < h; ++j)
                    {
                        g[j * w + i] = s / (2 * R + 1);
                        s += t[Math.Clamp(j + R + 1, 0, h - 1) * w + i] - t[Math.Clamp(j - R, 0, h - 1) * w + i];
                    }
                }
            }
        }

        static float SampleGrid(float[] g, float gx, float gz)
        {
            int ix = (int)MathF.Floor(gx), iz = (int)MathF.Floor(gz);
            float fx = gx - ix, fz = gz - iz;
            float At(int i, int j) => g[Math.Clamp(j, 0, h - 1) * w + Math.Clamp(i, 0, w - 1)];
            static float Cr(float a, float b, float c, float e, float t) =>
                b + 0.5f * t * (c - a + t * (2f * a - 5f * b + 4f * c - e + t * (3f * (b - c) + e - a)));
            float r0 = Cr(At(ix - 1, iz - 1), At(ix, iz - 1), At(ix + 1, iz - 1), At(ix + 2, iz - 1), fx);
            float r1 = Cr(At(ix - 1, iz), At(ix, iz), At(ix + 1, iz), At(ix + 2, iz), fx);
            float r2 = Cr(At(ix - 1, iz + 1), At(ix, iz + 1), At(ix + 1, iz + 1), At(ix + 2, iz + 1), fx);
            float r3 = Cr(At(ix - 1, iz + 2), At(ix, iz + 2), At(ix + 1, iz + 2), At(ix + 2, iz + 2), fx);
            return Cr(r0, r1, r2, r3, fz);
        }

        static float WildHeight(float x, float z)
        {
            float hills = Fbm(x * 0.0035f, z * 0.0035f, 5) * 45f;
            float mtn = Ridged(x * 0.0024f + 5f, z * 0.0024f + 9f, 5) * 110f * Smooth01((Fbm(x * 0.0007f + 3.7f, z * 0.0007f - 8.2f, 3) + 0.05f) / 0.3f);
            return hills + mtn;
        }

        static float IslandHeight(float x, float z)
        {
            float best = -1e9f;
            float bx = x0 + (w - 1) * cell * 0.58f, bz = z0 + (h - 1) * cell + 8600f;
            float wx = Fbm(x * 0.0006f + 2.2f, z * 0.0006f + 9.4f, 3) * 1300f, wz = Fbm(x * 0.0006f - 5.1f, z * 0.0006f + 1.7f, 3) * 1300f;
            float dx = (x + wx - bx) / 2900f, dz = (z + wz - bz) / 2100f;
            float r = MathF.Sqrt(dx * dx + dz * dz);
            float th = MathF.Atan2(dz, dx);
            float lobes = 0.45f * Fbm(MathF.Cos(th) * 1.5f + 6f, MathF.Sin(th) * 1.5f - 4f, 3) + 0.18f * Fbm(MathF.Cos(th) * 4f - 2f, MathF.Sin(th) * 4f + 3f, 3);
            float core = (1f + lobes - r) * 2000f + Fbm(x * 0.0025f + 4f, z * 0.0025f, 3) * 300f;
            if (core > -600f) best = Math.Max(best, core * 0.04f + (WildHeight(x, z) * 0.75f + 25f) * Smooth01(core / 600f));
            return best;
        }

        static float MainlandCoast(float x, float z)
        {
            float hx = 9800f * CoastX, hz = 9000f * CoastZ;
            float mx = x0 + (w - 1) * cell * 0.56f, mz = z0 + (h - 1) * cell * 0.55f;
            float wx = Fbm(x * 0.00035f + 4.4f, z * 0.00035f - 1.9f, 3) * 0.10f, wz = Fbm(x * 0.00035f - 7.3f, z * 0.00035f + 2.6f, 3) * 0.10f;
            float u = (x - mx) / hx + wx, v = (z - mz) / hz + wz;
            float re = MathF.Pow(MathF.Pow(MathF.Abs(u), 2.1f) + MathF.Pow(MathF.Abs(v), 2.1f), 1f / 2.1f);
            float th = MathF.Atan2(v, u), c = MathF.Cos(th), sn = MathF.Sin(th);
            float R = 1.02f + 0.6f * Fbm(c * 1.3f + 3.1f, sn * 1.3f - 2.2f, 3) + 0.22f * Fbm(c * 4.2f + 8f, sn * 4.2f + 1f, 3);
            return (R - re) * Math.Min(hx, hz) + 160f * Fbm(x * 0.0024f - 3f, z * 0.0024f + 6f, 3);
        }

        public static void SetRiverMouths(string txt)
        {
            mouths.Clear(); rsegs.Clear(); rgrid = null;
            if (w == 0 || string.IsNullOrEmpty(txt)) return;
            var ci = CultureInfo.InvariantCulture;
            string[] lines = txt.Replace("\r", "").Split('\n');
            int li = 0;
            while (li < lines.Length)
            {
                string line = lines[li++].Trim();
                if (!line.StartsWith("R")) continue;
                string[] hp = line.Substring(1).Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
                if (hp.Length < 3) continue;
                float hw = float.Parse(hp[0], ci); int n = int.Parse(hp[2], ci);
                var xs = new List<float>(); var zs = new List<float>();
                for (int k = 0; k < n && li < lines.Length; ++k)
                {
                    string[] t = lines[li++].Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
                    if (t.Length < 2) { --k; continue; }
                    xs.Add(float.Parse(t[0], ci)); zs.Add(float.Parse(t[1], ci));
                }
                n = xs.Count;
                if (n < 2) continue;
                float rw = Clamp(hw * MapK * 2.2f, 1.6f, 4.5f);
                for (int k = 1; k < n; ++k) rsegs.Add(new RiverSeg { ax = xs[k - 1] * MapK, az = zs[k - 1] * MapK, bx = xs[k] * MapK, bz = zs[k] * MapK, hw = rw });
                if (n < 6) continue;
                float mx = xs[n - 1], mz = zs[n - 1];
                float oc = SampleGrid(ocean, Clamp((mx - x0) / cell, 0f, w - 1f), Clamp((mz - z0) / cell, 0f, h - 1f));
                if (oc < 0.15f) continue;
                float dx = mx - xs[n - 6], dz = mz - zs[n - 6]; float l = MathF.Sqrt(dx * dx + dz * dz) + 1e-3f; dx /= l; dz /= l;
                mouths.Add(new Mouth { x = mx, z = mz, dx = dx, dz = dz, hw = hw });
            }
            BuildRiverGrid();
        }

        static void BuildRiverGrid()
        {
            foreach (var mo in mouths)
            {
                float px = mo.x, pz = mo.z;
                for (float t = 16f; t <= 7000f; t += 16f)
                {
                    float c = -420f * Fbm(t * 0.0009f + mo.x * 0.001f, 3f, 3) * Smooth01(t / 800f);
                    float cx = mo.x + mo.dx * t + mo.dz * c, cz = mo.z + mo.dz * t - mo.dx * c;
                    float ww = Clamp(mo.hw * (0.8f + t * 0.00012f) * MapK * 2.2f, 1.6f, 5.5f);
                    rsegs.Add(new RiverSeg { ax = px * MapK, az = pz * MapK, bx = cx * MapK, bz = cz * MapK, hw = ww });
                    px = cx; pz = cz;
                    if (MainlandCoast(cx, cz) < -60f) break;
                }
            }
            if (rsegs.Count == 0) return;
            float ax0 = 1e9f, az0 = 1e9f, ax1 = -1e9f, az1 = -1e9f;
            foreach (var r in rsegs)
            {
                ax0 = Math.Min(ax0, Math.Min(r.ax, r.bx)); az0 = Math.Min(az0, Math.Min(r.az, r.bz));
                ax1 = Math.Max(ax1, Math.Max(r.ax, r.bx)); az1 = Math.Max(az1, Math.Max(r.az, r.bz));
            }
            const float C = 16f, M = 24f;
            rgX = ax0 - M; rgZ = az0 - M;
            rgW = (int)((ax1 - ax0 + 2 * M) / C) + 1; rgH = (int)((az1 - az0 + 2 * M) / C) + 1;
            rgrid = new List<int>[rgW * rgH];
            for (int i = 0; i < rgrid.Length; ++i) rgrid[i] = new List<int>();
            for (int i = 0; i < rsegs.Count; ++i)
            {
                var r = rsegs[i]; float mm = r.hw + 14f;
                int i0 = Math.Max(0, (int)((Math.Min(r.ax, r.bx) - mm - rgX) / C)), i1 = Math.Min(rgW - 1, (int)((Math.Max(r.ax, r.bx) + mm - rgX) / C));
                int j0 = Math.Max(0, (int)((Math.Min(r.az, r.bz) - mm - rgZ) / C)), j1 = Math.Min(rgH - 1, (int)((Math.Max(r.az, r.bz) + mm - rgZ) / C));
                for (int j = j0; j <= j1; ++j) for (int k = i0; k <= i1; ++k) rgrid[j * rgW + k].Add(i);
            }
        }

        /// <summary>Distance (world m) from the nearest river bank, &lt; 0 inside the channel; 99 when none is near.</summary>
        public static float RiverDist(float x, float z)
        {
            if (rgrid == null) return 99f;
            int i = (int)((x - rgX) / 16f), j = (int)((z - rgZ) / 16f);
            if (x < rgX || z < rgZ || i >= rgW || j >= rgH) return 99f;
            float best = 99f;
            foreach (int k in rgrid[j * rgW + i])
            {
                var r = rsegs[k];
                float dx = r.bx - r.ax, dz = r.bz - r.az, l2 = dx * dx + dz * dz;
                float t = l2 > 0 ? Clamp(((x - r.ax) * dx + (z - r.az) * dz) / l2, 0f, 1f) : 0f;
                float ex = r.ax + dx * t - x, ez = r.az + dz * t - z;
                best = Math.Min(best, MathF.Sqrt(ex * ex + ez * ez) - r.hw);
            }
            return best;
        }

        static float SrcHeight(float x, float z)
        {
            float gx = (x - x0) / cell, gz = (z - z0) / cell;
            float W = w - 1, Hh = h - 1;
            float cx = Clamp(gx, 0f, W), cz = Clamp(gz, 0f, Hh);
            float hh = SampleGrid(m, cx, cz);
            float outd = MathF.Sqrt((gx - cx) * (gx - cx) + (gz - cz) * (gz - cz)) * cell;
            float coast = MainlandCoast(x, z);
            if (coast > -700f)
            {
                float oc = Math.Max(Clamp(SampleGrid(ocean, cx, cz), 0f, 1f), Smooth01(outd / 500f));
                float fill = Math.Max(WildHeight(x, z) * 0.7f + 22f, 6f);
                hh = Lerp(hh, fill, Smooth01(oc * 1.25f));
                foreach (var mo in mouths)
                {
                    float rx = x - mo.x, rz = z - mo.z, t = rx * mo.dx + rz * mo.dz;
                    if (t < -200f || t > 7000f) continue;
                    float tc = Math.Max(t, 0f);
                    float side = MathF.Abs(rx * mo.dz - rz * mo.dx + 420f * Fbm(t * 0.0009f + mo.x * 0.001f, 3f, 3) * Smooth01(t / 800f));
                    float wdt = mo.hw * (0.8f + tc * 0.00012f), bed = -2.8f - tc * 0.0008f;
                    float k = Smooth01((side - wdt) / (40f + tc * 0.02f));
                    hh = Lerp(Math.Min(hh, bed), hh, Math.Max(k, 1f - Smooth01((t + 200f) / 200f)));
                }
            }
            else hh = Math.Min(hh, -9f);
            {
                float e = Smooth01((250f - coast) / 650f);
                if (e > 0f)
                {
                    float seaFloor = Math.Max(-14f - Math.Max(-coast, 0f) * 0.02f, -48f - 12f * Fbm(x * 0.002f, z * 0.002f, 2));
                    hh = Lerp(hh, Math.Min(hh, seaFloor), e);
                }
            }
            if (coast < 400f) hh = Math.Max(hh, IslandHeight(x, z));
            return hh;
        }

        /// <summary>Height in world metres (sea level 0).</summary>
        public static float HeightAt(float x, float z)
        {
            float detail = Fbm(x * 0.035f + 11f, z * 0.035f - 7f, 3) * 1.4f + Fbm(x * 0.011f - 4f, z * 0.011f + 2f, 3) * 1.6f;
            if (w == 0) return WildHeight(x, z) + detail;
            float hh = VScale(SrcHeight(x / MapK, z / MapK));
            {
                float rd = RiverDist(x, z);
                if (rd < 10f)
                {
                    float bed = -0.9f - 0.12f * Math.Max(0f, -rd);
                    float k = Smooth01((rd + 0.6f) / 7f);
                    hh = Lerp(Math.Min(hh, bed), hh, k);
                }
            }
            if (hh < -0.8f)
            {
                float uw = Smooth01((-0.8f - hh) / 1.8f);
                float mask = Smooth01((Fbm(x * 0.0011f - 5f, z * 0.0011f + 8f, 2) + 0.02f) / 0.18f);
                if (mask > 0f)
                {
                    float n = Fbm(x * 0.011f + 13f + 0.3f * Fbm(x * 0.03f, z * 0.03f, 2), z * 0.011f - 21f, 3);
                    float tr = 1f - Smooth01(MathF.Abs(n) / 0.028f);
                    hh -= tr * tr * (3f - 2f * tr) * mask * uw * 1.3f;
                }
            }
            {
                float b = 1f - Smooth01(MathF.Abs(hh) / 3f);
                hh *= 1f - 0.65f * b;
            }
            float landK = Smooth01((hh - 1.5f) / 6f);
            return hh + detail * (0.15f + 0.85f * landK);
        }

        /// <summary>Height of the 2 m triangle grid (same diagonal split as the native renderer).</summary>
        public static float GroundAt(float x, float z)
        {
            float gx = x / Spacing, gz = z / Spacing;
            float fx0 = MathF.Floor(gx), fz0 = MathF.Floor(gz);
            float fx = gx - fx0, fz = gz - fz0;
            float X = fx0 * Spacing, Z = fz0 * Spacing;
            float ha = HeightAt(X, Z), hb = HeightAt(X + Spacing, Z), hc = HeightAt(X, Z + Spacing), hd = HeightAt(X + Spacing, Z + Spacing);
            if (fx + fz <= 1f) return ha + (hb - ha) * fx + (hc - ha) * fz;
            return hd + (hc - hd) * (1f - fx) + (hb - hd) * (1f - fz);
        }

        public static UnityEngine.Vector3 NormalAt(float x, float z)
        {
            const float e = 0.35f;
            var n = new UnityEngine.Vector3(GroundAt(x - e, z) - GroundAt(x + e, z), 2f * e, GroundAt(x, z - e) - GroundAt(x, z + e));
            return n.normalized;
        }

        /// <summary>World bounds (x0, z0, x1, z1) that hold the mainland and the big island.</summary>
        public static UnityEngine.Rect WorldRect()
        {
            if (w == 0) return new UnityEngine.Rect(-1024, -1024, 2048, 2048);
            float ax = x0 * MapK, az = z0 * MapK, bx = (x0 + (w - 1) * cell) * MapK, bz = (z0 + (h - 1) * cell + 8600f + 3200f) * MapK;
            return UnityEngine.Rect.MinMaxRect(ax - 200f, az - 200f, bx + 200f, bz + 200f);
        }
    }
}
