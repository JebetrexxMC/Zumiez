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
enum Mood { MOOD_CALM = 0, MOOD_CURIOUS, MOOD_TIRED, MOOD_EXHAUSTED, MOOD_COLD, MOOD_NERVOUS, MOOD_PANIC };
const char* MoodName(int mood);

struct AnimState {
    float time = 0;          // seconds alive (breathing etc.)
    float phase = 0;         // gait phase 0..1
    float speed = 0;         // current ground speed m/s (smoothed)
    float turn = 0;          // turn rate rad/s (lean)
    float seed = 0;          // per-character variation
    // ---- inputs from the game
    float groundOfs[2] = { 0, 0 };          // ground height under each foot relative to the character origin (m)
    V3 groundN[2] = { V3(0, 1, 0), V3(0, 1, 0) };   // ground normal under each foot (model space)
    // 0.12.9: ground height function + character position / yaw so the animator samples the ground under this
    // frame's feet (no one-frame lag) and lowers the hips enough that a leg never has to over-stretch downhill
    float (*groundFn)(float x, float z) = nullptr;
    V3 wpos; float wyaw = 0;
    float stamina = 1;       // 0..1
    bool exhausted = false;  // ran out of stamina (recovers above 45%)
    float cold = 0;          // 0..1 (altitude / snow, night chill)
    float fear = 0;          // 0..1 (darkness)
    bool aimOn = false;      // first person: the head follows the camera
    float aimYaw = 0, aimPitch = 0;   // relative to the body, radians (pitch + = down)
    float climb = 0;         // 0..1 climbing a steep slope with the ice axe (target, smoothed by the animator)
    float axeTrac = 0;       // 0..1 steep ice (> 40 deg): piolet traction swing; 0 = piolet canne (axe as a cane, spike planted uphill)
    float axeTracW = 0;      // animator: smoothed traction weight
    int axePlants = 0;       // animator: counts each pick / spike plant (the game plays a sound when it changes)
    float axeU = 0;          // animator: right-arm swing cycle 0..1
    float slope = 0;         // uphill angle along the facing direction, radians (+ up, - down)
    int holdItem = 0;        // 0 nothing, 1 small item in the right hand, 2 item in both hands, 3 ice axe (hangs / climbs)
    float ragdoll = 0;       // 0..1 limp ragdoll body while falling / tumbling down a slope (target, smoothed)
    float ragFlail = 0;      // 0..1 how hard the limbs flail (speed of the fall)
    float ragW = 0, ragT = 0; // animator: smoothed ragdoll weight, time in the fall
    float swim = 0;          // 0..1 swimming (target, smoothed by the animator)
    float swimSpd = 0;       // swimming speed m/s (stroke rate)
    float swimW = 0, swimPh = 0; // animator: smoothed swim weight, stroke phase 0..1
    bool holdPalmUp = false; // round item (apple): rests on the upturned palm instead of a side grip
    float holdW = 0;         // 0..1 item raised in the hand (pick-up animation, set by the animator from holdItem)
    float useT = -1;         // 0..1 eating / drinking / bandaging (hand to the mouth), < 0 none
    // ---- behaviour state (owned by the animator)
    uint32_t rng = 0;
    float breathPh = 0;
    float lookYaw = 0, lookPitch = 0, lookVY = 0, lookVP = 0, lookTY = 0, lookTP = 0, lookTimer = 1.5f;
    float weight = 0, weightV = 0, weightT = 0, weightTimer = 4.f;
    int fidgetKind = -1; float fidgetT = 0, fidgetTimer = 7.f;
    float startle = 0;
    float tiredW = 0, exhaustW = 0, coldW = 0, fearW = 0;
    float drop = 0;          // pelvis lowered for uneven ground
    float climbW = 0, slopeS = 0;
    int mood = MOOD_CALM;
};

struct Pose {
    std::vector<M4> world;   // per bone, model space
    std::vector<M4> skin;    // world * invRest
    V3 rootOffset;           // pelvis bob, applied by the skeleton
    // grip of each hand (model space): palm centre, finger direction, palm normal (out of the palm), thumb direction
    V3 grip[2], gripDir[2], gripN[2], gripThumb[2];
};

// Retargeted loop converted from a DayZ Mod RTM (Tools/dayz/rtm2zanim.py): per bone a model-space rotation track
// (bind -> animated, our axes) and the source bind direction, plus a hip-centre track. Phase 0 = left foot forward.
struct ZClip {
    struct Track { std::string bone; V3 bindDir; std::vector<Q> q; };
    std::vector<Track> tracks;
    std::vector<V3> root;
    int samples = 0;
    float stride = 1, legLen = 0.84f;   // metres per cycle and source leg length (source units)
};
bool ZLoadClip(ZClip& c, const uint8_t* data, size_t size);

struct Animator {
    // resolved bone indices
    int pelvis = -1, spine1 = -1, spine2 = -1, spine3 = -1, neck = -1, head = -1;
    int thigh[2] = { -1, -1 }, calf[2] = { -1, -1 }, foot[2] = { -1, -1 }, ball[2] = { -1, -1 };
    int clav[2] = { -1, -1 }, upper[2] = { -1, -1 }, lower[2] = { -1, -1 }, hand[2] = { -1, -1 }, thumb[2] = { -1, -1 };
    std::vector<int> fingers[2];
    std::vector<int> fingerLevel[2];   // 0,1,2 = proximal, middle, distal
    std::vector<int8_t> role;          // per bone: what constraint applies
    float legLen = 0.9f;
    V3 restAnkle[2];
    // DayZ run clip (optional)
    const ZClip* run = nullptr;
    std::vector<int> clipBone, clipParent;   // per track: our bone, index of the parent's track (-1 none)
    std::vector<Q> clipAlign;                // per track: our rest direction -> source bind direction
    float clipScale = 1, clipLift = 0;
    void Bind(const ZModel& m, const ZClip* runClip = nullptr);
    // Advances the gait / behaviour and builds the pose.
    void Update(const ZModel& m, AnimState& s, float dt, Pose& out) const;
};
