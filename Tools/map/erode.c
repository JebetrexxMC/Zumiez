// Zumiez - terrain erosion helper for make_map.py (built with: gcc -O2 -shared -fPIC erode.c -o erode.so)
// Hydraulic droplet erosion (water picks up sediment on steep fast flow, drops it where it slows down) followed by
// thermal erosion (material slides down where the slope is steeper than the talus angle).
// h: row-major heights in metres, w x hgt cells of `cell` metres. land: 1 where erosion may act.
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rs = 2463534242u;
static float rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs & 0xffffff) / 16777216.f; }

static void grad(const float* h, int w, int H, float x, float y, float* gx, float* gy, float* hh)
{
    int ix = (int)x, iy = (int)y; float fx = x - ix, fy = y - iy;
    const float* p = h + iy * w + ix;
    float a = p[0], b = p[1], c = p[w], d = p[w + 1];
    *gx = (b - a) * (1 - fy) + (d - c) * fy;
    *gy = (c - a) * (1 - fx) + (d - b) * fx;
    *hh = a * (1 - fx) * (1 - fy) + b * fx * (1 - fy) + c * (1 - fx) * fy + d * fx * fy;
}

void erode(float* h, const uint8_t* land, int w, int H, float cell, int drops, uint32_t seed,
           float strength, int thermalIters, float talus)
{
    rs = seed | 1u;
    const float inertia = 0.06f, capK = 3.0f, minSlope = 0.012f, erodeK = 0.12f * strength, depK = 0.12f,
                evap = 0.012f, gravity = 9.0f;
    const int maxSteps = 90, R = 2;
    // brush weights for radius R
    float wts[(2 * R + 1) * (2 * R + 1)]; float wsum = 0;
    for (int j = -R; j <= R; ++j) for (int i = -R; i <= R; ++i) { float d = sqrtf((float)(i * i + j * j)); float v = d < R + 0.5f ? (R + 0.5f - d) : 0; wts[(j + R) * (2 * R + 1) + i + R] = v; wsum += v; }
    for (int k = 0; k < (2 * R + 1) * (2 * R + 1); ++k) wts[k] /= wsum;
    for (int n = 0; n < drops; ++n) {
        float x = 2 + rnd() * (w - 5), y = 2 + rnd() * (H - 5);
        if (!land[(int)y * w + (int)x]) continue;
        float dx = 0, dy = 0, vel = 1, water = 1, sed = 0;
        for (int s = 0; s < maxSteps; ++s) {
            int ix = (int)x, iy = (int)y;
            float gx, gy, h0; grad(h, w, H, x, y, &gx, &gy, &h0);
            dx = dx * inertia - gx * (1 - inertia); dy = dy * inertia - gy * (1 - inertia);
            float l = sqrtf(dx * dx + dy * dy); if (l < 1e-6f) { float a = rnd() * 6.283f; dx = cosf(a); dy = sinf(a); l = 1; }
            dx /= l; dy /= l;
            float nx = x + dx, ny = y + dy;
            if (nx < 2 || ny < 2 || nx >= w - 3 || ny >= H - 3) break;
            float g2x, g2y, h1; grad(h, w, H, nx, ny, &g2x, &g2y, &h1);
            float dh = h1 - h0;   // metres
            if (h0 < 0.3f) break;  // reached the sea / river water
            float slope = -dh / cell;
            float cap = fmaxf(slope, minSlope) * vel * water * capK;
            float fx = x - ix, fy = y - iy;
            if (sed > cap || dh > 0) {
                float amt = dh > 0 ? fminf(dh, sed) : (sed - cap) * depK;
                sed -= amt;
                const int kk[4] = { iy * w + ix, iy * w + ix + 1, (iy + 1) * w + ix, (iy + 1) * w + ix + 1 };
                const float ww[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
                for (int q = 0; q < 4; ++q) if (land[kk[q]]) h[kk[q]] += amt * ww[q];   // never fill the rivers / the sea
            } else {
                float amt = fminf((cap - sed) * erodeK, -dh);
                for (int j = -R; j <= R; ++j) for (int i = -R; i <= R; ++i) {
                    int px = ix + i, py = iy + j;
                    if (px < 0 || py < 0 || px >= w || py >= H || !land[py * w + px]) continue;
                    float e = amt * wts[(j + R) * (2 * R + 1) + i + R];
                    float* c = &h[py * w + px];
                    if (*c - e < 0.5f) e = fmaxf(0.f, *c - 0.5f);
                    *c -= e; sed += e;
                }
            }
            vel = sqrtf(fmaxf(0.f, vel * vel - dh / cell * gravity));
            water *= 1 - evap;
            x = nx; y = ny;
        }
    }
    // thermal erosion: slopes steeper than `talus` (rise / run) shed material to the lower neighbours
    float* d = (float*)malloc(sizeof(float) * w * H);
    const float lim = talus * cell;
    for (int it = 0; it < thermalIters; ++it) {
        memset(d, 0, sizeof(float) * w * H);
        for (int j = 1; j < H - 1; ++j) for (int i = 1; i < w - 1; ++i) {
            int k = j * w + i; if (!land[k]) continue;
            float hc = h[k], tot = 0, mx = 0;
            float dd[4]; int nk[4] = { k - 1, k + 1, k - w, k + w };
            for (int q = 0; q < 4; ++q) { float df = hc - h[nk[q]]; dd[q] = df > lim ? df - lim : 0; tot += dd[q]; if (dd[q] > mx) mx = dd[q]; }
            if (tot <= 0) continue;
            float mv = mx * 0.25f;
            for (int q = 0; q < 4; ++q) if (dd[q] > 0 && land[nk[q]]) { float a = mv * dd[q] / tot; d[nk[q]] += a; d[k] -= a; }
        }
        for (int k = 0; k < w * H; ++k) h[k] += d[k];
    }
    free(d);
}
