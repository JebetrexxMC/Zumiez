// Zumiez - character: ZMSH v2 loader (written by Tools/blender/make_characters.py), skeleton and procedural human animation.
// The CPU part (load + pose) has no GL in it so it can also be tested on the build machine (tools/posetest.cpp).
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "zmath.h"

struct ZPart {
    std::string name, tex, nrm;
    uint32_t flags = 0;              // 1 alpha test (hair cards), 2 skin, 4 two-sided, 8 eye
    std::vector<uint8_t> verts;      // 32 bytes each: f32 pos[3], i8 n[4], f32 uv[2], u8 bone[4], u8 weight[4]
    std::vector<uint32_t> idx;
    uint32_t vcount = 0;
    // GPU
    unsigned vbo = 0, ibo = 0, vao = 0, texId = 0, nrmId = 0;
};
enum : uint32_t { ZP_ALPHA = 1, ZP_SKIN = 2, ZP_TWOSIDED = 4, ZP_EYE = 8 };

struct ZBone { std::string name; int parent = -1; float length = 0; M4 rest; M4 invRest; M4 localRest; Q restRot; };

struct ZModel {
    std::vector<ZBone> bones;
    std::vector<ZPart> parts;
    float height = 1.75f;            // from the head bone
    size_t vertexCount = 0, triCount = 0;
    int bone(const char* n) const { for (size_t i = 0; i < bones.size(); ++i) if (bones[i].name == n) return (int)i; return -1; }
};

bool ZLoad(ZModel& m, const uint8_t* data, size_t size, std::string* err);

// ---- animation ----
struct AnimState {
    float time = 0;          // seconds alive (breathing etc.)
    float phase = 0;         // gait phase 0..1
    float speed = 0;         // current ground speed m/s (smoothed)
    float turn = 0;          // turn rate rad/s (lean)
    float seed = 0;          // per-character variation
};

struct Pose {
    std::vector<M4> world;   // per bone, model space
    std::vector<M4> skin;    // world * invRest
    V3 rootOffset;           // pelvis bob, applied by the skeleton
};

struct Animator {
    // resolved bone indices
    int pelvis = -1, spine1 = -1, spine2 = -1, spine3 = -1, neck = -1, head = -1;
    int thigh[2] = { -1, -1 }, calf[2] = { -1, -1 }, foot[2] = { -1, -1 }, ball[2] = { -1, -1 };
    int clav[2] = { -1, -1 }, upper[2] = { -1, -1 }, lower[2] = { -1, -1 }, hand[2] = { -1, -1 };
    std::vector<int> fingers[2];
    float armDown[2] = { 0, 0 };    // radians to bring the A-pose arm down to the side
    float legLen = 0.9f;
    void Bind(const ZModel& m);
    // Advances the gait and builds the pose.
    void Update(const ZModel& m, AnimState& s, float dt, Pose& out) const;
};
