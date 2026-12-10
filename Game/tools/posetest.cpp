// Host test: load a .zmesh, pose it with the game animator, write an OBJ (skinned positions) for inspection.
// g++ -std=c++17 -O2 -I../src posetest.cpp ../src/character.cpp -o posetest
// ./posetest Marcus.zmesh out.obj speed phase
#include "character.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
int main(int argc, char** argv)
{
    if (argc < 5) { std::printf("usage: posetest in.zmesh out.obj speed phase\n"); return 1; }
    FILE* f = std::fopen(argv[1], "rb"); if (!f) return 2;
    std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> d(n); std::fread(d.data(), 1, n, f); std::fclose(f);
    ZModel m; std::string err;
    if (!ZLoad(m, d.data(), d.size(), &err)) { std::printf("load: %s\n", err.c_str()); return 3; }
    std::printf("bones %zu parts %zu verts %zu tris %zu height %.2f\n", m.bones.size(), m.parts.size(), m.vertexCount, m.triCount, m.height);
    Animator a; a.Bind(m);
    std::printf("legLen %.3f\n", a.legLen);
    AnimState s; s.speed = std::atof(argv[3]);
    Pose p;
    // advance to the requested phase: Update adds freq*dt, so run tiny steps
    a.Update(m, s, 0.0f, p);
    float target = std::atof(argv[4]);
    for (int i = 0; i < 100000 && std::fabs(s.phase - target) > 0.002f; ++i) a.Update(m, s, 0.001f, p);
    a.Update(m, s, 0.0f, p);
    FILE* o = std::fopen(argv[2], "w");
    size_t base = 1;
    for (auto& part : m.parts) {
        std::fprintf(o, "o %s\n", part.name.c_str());
        for (uint32_t i = 0; i < part.vcount; ++i) {
            const uint8_t* v = &part.verts[i * 32];
            V3 pos; std::memcpy(&pos, v, 12);
            const uint8_t* bi = v + 24; const uint8_t* bw = v + 28;
            V3 r(0, 0, 0);
            for (int k = 0; k < 4; ++k) if (bw[k]) r = r + xform(p.skin[bi[k]], pos) * (bw[k] / 255.f);
            std::fprintf(o, "v %f %f %f\n", r.x, r.y, r.z);
        }
        for (size_t i = 0; i + 2 < part.idx.size(); i += 3) std::fprintf(o, "f %zu %zu %zu\n", part.idx[i] + base, part.idx[i + 1] + base, part.idx[i + 2] + base);
        base += part.vcount;
    }
    std::fclose(o);
    return 0;
}
