// Zumiez for Unity - noise helpers, a 1:1 port of Game/src/terrain.h (hash2, vnoise, fbm, ridged) and zmath.h.
// Kept bit-compatible with the C++ engine so the Unity world has the same hills, coast and rivers.
using System;

namespace Zumiez
{
    public static class ZNoise
    {
        public static float Clamp(float v, float a, float b) => v < a ? a : v > b ? b : v;
        public static float Lerp(float a, float b, float t) => a + (b - a) * t;
        public static float Smooth01(float x) { x = Clamp(x, 0f, 1f); return x * x * (3f - 2f * x); }

        public static float Hash2(int x, int y)
        {
            unchecked
            {
                uint h = (uint)x * 374761393u + (uint)y * 668265263u;
                h = (h ^ (h >> 13)) * 1274126177u;
                return (float)((h ^ (h >> 16)) & 0xffffff) / 16777215f;
            }
        }

        public static float VNoise(float x, float y)
        {
            int ix = (int)MathF.Floor(x), iy = (int)MathF.Floor(y);
            float fx = x - ix, fy = y - iy;
            fx = fx * fx * fx * (fx * (fx * 6 - 15) + 10);
            fy = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
            float a = Hash2(ix, iy), b = Hash2(ix + 1, iy), c = Hash2(ix, iy + 1), d = Hash2(ix + 1, iy + 1);
            return Lerp(Lerp(a, b, fx), Lerp(c, d, fx), fy) * 2f - 1f;
        }

        public static float Fbm(float x, float y, int oct)
        {
            float s = 0, a = 0.5f;
            for (int i = 0; i < oct; ++i)
            {
                s += a * VNoise(x, y);
                float nx = x * 1.6f - y * 1.2f, ny = x * 1.2f + y * 1.6f;
                x = nx; y = ny; a *= 0.5f;
            }
            return s;
        }

        public static float Ridged(float x, float y, int oct)
        {
            float s = 0, a = 0.5f, w = 1;
            for (int i = 0; i < oct; ++i)
            {
                float n = 1f - MathF.Abs(VNoise(x, y)); n *= n; n *= w; w = Clamp(n * 1.6f, 0, 1);
                s += a * n;
                float nx = x * 1.7f - y * 1.1f, ny = x * 1.1f + y * 1.7f;
                x = nx + 3.1f; y = ny - 1.7f; a *= 0.5f;
            }
            return s;
        }
    }
}
