// Zumiez - small vector / matrix / quaternion math (column-major, OpenGL conventions, Y up).
#pragma once
#include <cmath>
#include <cstring>

struct V3 { float x = 0, y = 0, z = 0; V3() {} V3(float a, float b, float c) : x(a), y(b), z(c) {} };
inline V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline V3 operator*(V3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
inline V3 operator-(V3 a) { return { -a.x, -a.y, -a.z }; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline float len(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 norm(V3 a) { float l = len(a); return l > 1e-8f ? a * (1.f / l) : V3(0, 1, 0); }
inline V3 lerp(V3 a, V3 b, float t) { return a + (b - a) * t; }
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth01(float x) { x = clampf(x, 0.f, 1.f); return x * x * (3.f - 2.f * x); }
constexpr float PI = 3.14159265358979f;
inline float rad(float d) { return d * PI / 180.f; }

struct Q { float x = 0, y = 0, z = 0, w = 1; };
inline Q qaxis(V3 axis, float a) { axis = norm(axis); float s = std::sin(a * .5f); return { axis.x * s, axis.y * s, axis.z * s, std::cos(a * .5f) }; }
inline Q operator*(Q a, Q b)
{
    return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
             a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
             a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}
inline Q qconj(Q q) { return { -q.x, -q.y, -q.z, q.w }; }
inline V3 qrot(Q q, V3 v) { V3 u(q.x, q.y, q.z); V3 t = cross(u, v) * 2.f; return v + t * q.w + cross(u, t); }

struct M4 {
    float m[16];
    M4() { std::memset(m, 0, sizeof m); m[0] = m[5] = m[10] = m[15] = 1; }
    float& operator()(int r, int c) { return m[c * 4 + r]; }
    float operator()(int r, int c) const { return m[c * 4 + r]; }
};
inline M4 operator*(const M4& a, const M4& b)
{
    M4 r;
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < 4; ++i)
            r.m[c * 4 + i] = a.m[0 * 4 + i] * b.m[c * 4 + 0] + a.m[1 * 4 + i] * b.m[c * 4 + 1] + a.m[2 * 4 + i] * b.m[c * 4 + 2] + a.m[3 * 4 + i] * b.m[c * 4 + 3];
    return r;
}
inline V3 xform(const M4& a, V3 p) { return { a(0, 0) * p.x + a(0, 1) * p.y + a(0, 2) * p.z + a(0, 3), a(1, 0) * p.x + a(1, 1) * p.y + a(1, 2) * p.z + a(1, 3), a(2, 0) * p.x + a(2, 1) * p.y + a(2, 2) * p.z + a(2, 3) }; }
inline V3 xdir(const M4& a, V3 p) { return { a(0, 0) * p.x + a(0, 1) * p.y + a(0, 2) * p.z, a(1, 0) * p.x + a(1, 1) * p.y + a(1, 2) * p.z, a(2, 0) * p.x + a(2, 1) * p.y + a(2, 2) * p.z }; }
inline M4 translate(V3 t) { M4 r; r(0, 3) = t.x; r(1, 3) = t.y; r(2, 3) = t.z; return r; }
inline M4 scale4(float s) { M4 r; r(0, 0) = r(1, 1) = r(2, 2) = s; return r; }
inline M4 fromQ(Q q)
{
    M4 r; float x = q.x, y = q.y, z = q.z, w = q.w;
    r(0, 0) = 1 - 2 * (y * y + z * z); r(0, 1) = 2 * (x * y - z * w); r(0, 2) = 2 * (x * z + y * w);
    r(1, 0) = 2 * (x * y + z * w); r(1, 1) = 1 - 2 * (x * x + z * z); r(1, 2) = 2 * (y * z - x * w);
    r(2, 0) = 2 * (x * z - y * w); r(2, 1) = 2 * (y * z + x * w); r(2, 2) = 1 - 2 * (x * x + y * y);
    return r;
}
inline Q toQ(const M4& m)   // rotation part (orthonormal)
{
    Q q; float t = m(0, 0) + m(1, 1) + m(2, 2);
    if (t > 0) { float s = std::sqrt(t + 1.f) * 2; q.w = .25f * s; q.x = (m(2, 1) - m(1, 2)) / s; q.y = (m(0, 2) - m(2, 0)) / s; q.z = (m(1, 0) - m(0, 1)) / s; }
    else if (m(0, 0) > m(1, 1) && m(0, 0) > m(2, 2)) { float s = std::sqrt(1.f + m(0, 0) - m(1, 1) - m(2, 2)) * 2; q.w = (m(2, 1) - m(1, 2)) / s; q.x = .25f * s; q.y = (m(0, 1) + m(1, 0)) / s; q.z = (m(0, 2) + m(2, 0)) / s; }
    else if (m(1, 1) > m(2, 2)) { float s = std::sqrt(1.f + m(1, 1) - m(0, 0) - m(2, 2)) * 2; q.w = (m(0, 2) - m(2, 0)) / s; q.x = (m(0, 1) + m(1, 0)) / s; q.y = .25f * s; q.z = (m(1, 2) + m(2, 1)) / s; }
    else { float s = std::sqrt(1.f + m(2, 2) - m(0, 0) - m(1, 1)) * 2; q.w = (m(1, 0) - m(0, 1)) / s; q.x = (m(0, 2) + m(2, 0)) / s; q.y = (m(1, 2) + m(2, 1)) / s; q.z = .25f * s; }
    return q;
}
inline M4 inverseRigid(const M4& a)   // rotation + translation (+ uniform scale ignored)
{
    M4 r;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r(i, j) = a(j, i);
    V3 t(a(0, 3), a(1, 3), a(2, 3));
    V3 nt = xdir(r, t);
    r(0, 3) = -nt.x; r(1, 3) = -nt.y; r(2, 3) = -nt.z;
    return r;
}
inline M4 perspective(float fovy, float aspect, float n, float f)
{
    M4 r; float t = 1.f / std::tan(fovy * .5f);
    r(0, 0) = t / aspect; r(1, 1) = t; r(2, 2) = (f + n) / (n - f); r(2, 3) = 2 * f * n / (n - f); r(3, 2) = -1; r(3, 3) = 0;
    return r;
}
inline M4 ortho(float l, float rr, float b, float t, float n, float f)
{
    M4 r; r(0, 0) = 2 / (rr - l); r(1, 1) = 2 / (t - b); r(2, 2) = -2 / (f - n);
    r(0, 3) = -(rr + l) / (rr - l); r(1, 3) = -(t + b) / (t - b); r(2, 3) = -(f + n) / (f - n);
    return r;
}
inline M4 lookAt(V3 eye, V3 at, V3 up)
{
    V3 f = norm(at - eye), s = norm(cross(f, up)), u = cross(s, f);
    M4 r;
    r(0, 0) = s.x; r(0, 1) = s.y; r(0, 2) = s.z;
    r(1, 0) = u.x; r(1, 1) = u.y; r(1, 2) = u.z;
    r(2, 0) = -f.x; r(2, 1) = -f.y; r(2, 2) = -f.z;
    r(0, 3) = -dot(s, eye); r(1, 3) = -dot(u, eye); r(2, 3) = dot(f, eye);
    return r;
}
inline M4 rotY(float a) { return fromQ(qaxis(V3(0, 1, 0), a)); }
