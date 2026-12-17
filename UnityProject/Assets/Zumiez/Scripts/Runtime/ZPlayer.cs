// Zumiez for Unity - the survivor: movement on the height field, stamina, wading / swimming / diving, slope limits
// with the ice axe and small-bump climbing (0.12.9), third-person (over the shoulder) and first-person cameras,
// and a procedural walk / run cycle on the MPFB2 skeleton (thigh / calf / upperarm / lowerarm bones).
// Movement is a port of UpdateGame() in Game/src/main.cpp.
using UnityEngine;
using static Zumiez.ZNoise;

namespace Zumiez
{
    public class ZPlayer : MonoBehaviour
    {
        public Vector3 pos;
        public float yaw, speed, camYaw, camPitch = -0.15f;
        public bool fpp, swim, dive, dead;
        public float stamina = 1f; public bool exhausted;
        public Vector2 move;              // joystick / keys, x right, y forward
        public Vector2 look;              // pixels this frame
        public bool runHeld;
        public int heldItem = -1;         // hotbar index
        public ZGame game;

        Transform body, cam;
        float phase, divePitch, bob;
        Transform[] bones = new Transform[10];
        Quaternion[] bindRel = new Quaternion[10];
        static readonly string[] BoneNames = { "thigh_l", "calf_l", "thigh_r", "calf_r", "upperarm_l", "lowerarm_l", "upperarm_r", "lowerarm_r", "spine_02", "pelvis" };

        public void Init(ZGame g, GameObject model, Transform camera, Vector3 spawn)
        {
            game = g; cam = camera;
            body = model.transform; body.SetParent(transform, false);
            pos = spawn; yaw = 0; camYaw = 0;
            for (int i = 0; i < BoneNames.Length; ++i)
            {
                bones[i] = FindDeep(body, BoneNames[i]);
                if (bones[i] != null) bindRel[i] = Quaternion.Inverse(body.rotation) * bones[i].rotation;
            }
            fpp = g.set.fppDefault == 1;
        }

        static Transform FindDeep(Transform t, string n)
        {
            if (t.name == n) return t;
            for (int i = 0; i < t.childCount; ++i) { var r = FindDeep(t.GetChild(i), n); if (r != null) return r; }
            return null;
        }

        bool HoldingAxe() => heldItem >= 0 && game.hotbar[heldItem].id == (int)ItemId.IceAxe && !exhausted;

        public void Tick(float dt)
        {
            float sens = 0.0025f + 0.009f * game.set.sens;
            float invY = game.set.invertY != 0 ? -1f : 1f;
            camYaw += look.x * sens;
            float lo = dive ? -68f * Mathf.Deg2Rad : -30f * Mathf.Deg2Rad;
            camPitch = Mathf.Clamp(camPitch + look.y * sens * invY, fpp ? -70f * Mathf.Deg2Rad : lo, fpp ? 75f * Mathf.Deg2Rad : 65f * Mathf.Deg2Rad);
            look = Vector2.zero;

            float jx = move.x, jy = move.y;
            float mag = Mathf.Min(1f, Mathf.Sqrt(jx * jx + jy * jy));
            if (mag < 0.08f || dead) { jx = jy = 0; mag = 0; }
            var fg = new Vector3(Mathf.Sin(camYaw), 0, Mathf.Cos(camYaw));
            var rg = new Vector3(fg.z, 0, -fg.x);
            Vector3 dir = fg * jy + rg * jx;

            bool wantRun = mag > 0.85f || (runHeld && mag > 0.2f);
            float runSpeed = Mathf.Lerp(2.9f, 4.0f, Smooth01(stamina / 0.35f)) * Mathf.Lerp(0.85f, 1f, Smooth01(game.stats.energy / 0.3f));
            float target = wantRun && !exhausted ? runSpeed : Mathf.Min(1.4f, 1.4f * (mag / 0.85f));
            if (exhausted) target = Mathf.Min(target, 1.0f);
            float depthHere = -ZTerrain.GroundAt(pos.x, pos.z);
            if (swim) target = (wantRun && !exhausted ? 1.7f : Mathf.Min(1.05f, 1.05f * mag / 0.85f)) * (exhausted ? 0.6f : 1f);
            else if (depthHere > 0.3f) target *= Mathf.Lerp(1f, 0.45f, Smooth01((depthHere - 0.3f) / 0.95f));
            if (fpp && jy < -0.1f) target = Mathf.Min(target, 1.6f);

            // slopes: grade along the move direction (port of the 0.12.9 rules)
            Vector3 n = ZTerrain.NormalAt(pos.x, pos.z);
            var upHill = new Vector3(-n.x, 0, -n.z); upHill = upHill.sqrMagnitude > 1e-8f ? upHill.normalized : Vector3.forward;
            float tanSlope = Mathf.Sqrt(n.x * n.x + n.z * n.z) / Mathf.Max(0.05f, n.y);
            Vector3 mdir = dir.sqrMagnitude > 1e-6f ? dir.normalized : new Vector3(Mathf.Sin(yaw), 0, Mathf.Cos(yaw));
            float grade = Mathf.Atan(tanSlope * Vector3.Dot(upHill, mdir));
            bool axe = HoldingAxe();
            float maxGrade = (axe ? 72f : 38f) * Mathf.Deg2Rad;
            if (!swim && mag > 0f)
            {
                if (grade > maxGrade)
                {
                    // small bumps: climb them if the ground ahead rises less than ~2.6 m before it levels off
                    float rise = 0, h0 = ZTerrain.GroundAt(pos.x, pos.z);
                    for (float s = 1f; s <= 8f; s += 1f) rise = Mathf.Max(rise, ZTerrain.GroundAt(pos.x + mdir.x * s, pos.z + mdir.z * s) - h0);
                    if (rise < 2.6f) target *= 0.65f;
                    else { target = 0; game.Toast("TOO STEEP - YOU NEED AN ICE AXE"); }
                }
                else if (grade > 20f * Mathf.Deg2Rad) target *= Mathf.Lerp(1f, axe ? 0.55f : 0.4f, Smooth01((grade - 0.35f) / 0.4f));
                else if (grade < -35f * Mathf.Deg2Rad) target = Mathf.Min(target, 1.8f);   // careful steps on steep descents
                if (axe && grade > 24f * Mathf.Deg2Rad) stamina -= dt * 0.035f;
            }

            float acc = target > speed ? 5f : 7f;
            speed += Mathf.Clamp(target - speed, -acc * dt, acc * dt);
            if (swim) stamina -= dt * (speed > 1.3f ? 0.075f : 0.018f + 0.012f * Smooth01(speed));
            else if (speed > 2.4f) stamina -= dt * 0.105f;
            else stamina += dt * (speed < 0.2f ? 0.11f : 0.06f);
            stamina = Mathf.Clamp01(stamina);
            if (stamina <= 0.01f) exhausted = true;
            if (exhausted && stamina > 0.45f) exhausted = false;

            if (mag > 0f)
            {
                float want = Mathf.Atan2(mdir.x, mdir.z);
                if (fpp) want = camYaw;
                yaw = Mathf.LerpAngle(yaw * Mathf.Rad2Deg, want * Mathf.Rad2Deg, 1f - Mathf.Exp(-dt * 10f)) * Mathf.Deg2Rad;
            }
            pos += mdir * (speed * dt * (mag > 0 ? 1f : 0f));
            if (mag == 0f) pos += new Vector3(Mathf.Sin(yaw), 0, Mathf.Cos(yaw)) * speed * dt;
            if (game.world != null) pos = game.world.Collide(pos, 0.34f);

            // water: chest deep -> swim; dive with "down" while swimming
            float ground = ZTerrain.GroundAt(pos.x, pos.z);
            float depth = -ground;
            bool wasSwim = swim;
            swim = depth > 1.25f;
            if (swim && !wasSwim) game.audio?.Play("splash_small_0", pos);
            if (!swim) dive = false;
            if (swim)
            {
                float surf = -1.25f;
                float wantY = dive ? Mathf.Max(ground + 0.3f, surf - 2.5f) : surf;
                pos.y = Mathf.Lerp(pos.y, wantY, 1f - Mathf.Exp(-dt * 3f));
                divePitch = Mathf.Lerp(divePitch, dive ? 0.5f : 0f, dt * 2f);
                if (dive && pos.y < surf - 0.5f) stamina -= dt * 0.04f;
            }
            else pos.y = ground;

            transform.position = pos;
            transform.rotation = Quaternion.Euler((swim ? 60f + divePitch * 40f : 0f) * Mathf.Clamp01(speed + 0.3f), yaw * Mathf.Rad2Deg, 0);
            if (swim) transform.position = pos + Vector3.up * 1.0f;
            Animate(dt);
            UpdateCamera(dt);
        }

        void Animate(float dt)
        {
            float cadence = swim ? 0.9f : speed < 0.05f ? 0f : speed > 2.4f ? 1.45f + 0.12f * speed : 0.95f + 0.25f * speed;
            float before = Mathf.Sin(phase);
            phase += dt * cadence * Mathf.PI * 2f * 0.5f;
            if (!swim && speed > 0.25f && Mathf.Sign(before) != Mathf.Sign(Mathf.Sin(phase))) game.audio?.Step(pos, speed > 2.4f);
            float amp = swim ? 1.2f : Mathf.Clamp01(speed / 1.4f) * (speed > 2.4f ? 1.35f : 1f);
            float s = Mathf.Sin(phase), c = Mathf.Cos(phase);
            float thighL = 28f * s * amp, thighR = -28f * s * amp;
            float kneeL = Mathf.Max(0, -c) * 45f * amp + 4f, kneeR = Mathf.Max(0, c) * 45f * amp + 4f;
            float armL = -24f * s * amp, armR = 24f * s * amp;
            float lean = speed > 2.4f ? 9f : 2f * amp;
            Vector3 X = transform.right;
            float[] ang = { thighL, kneeL, thighR, kneeR, armL, armL * 0.6f - 18f * amp, armR, armR * 0.6f - 18f * amp, lean, 0 };
            int[] parent = { -1, 0, -1, 2, -1, 4, -1, 6, -1, -1 };
            Quaternion root = body != null ? body.rotation : transform.rotation;
            for (int i = 0; i < 9; ++i)
            {
                if (bones[i] == null) continue;
                float a = ang[i] + (parent[i] >= 0 ? ang[parent[i]] : 0f);
                bones[i].rotation = Quaternion.AngleAxis(a, X) * root * bindRel[i];
            }
            bob = Mathf.Abs(s) * 0.03f * amp;
            if (body != null) body.localPosition = new Vector3(0, -bob, 0);
        }

        void UpdateCamera(float dt)
        {
            if (cam == null) return;
            var rot = Quaternion.Euler(-camPitch * Mathf.Rad2Deg, camYaw * Mathf.Rad2Deg, 0);
            Vector3 eye;
            if (fpp)
            {
                eye = pos + Vector3.up * (swim ? -0.1f : 1.62f + (game.set.fppDefault == 1 ? bob : 0f));
                cam.position = eye; cam.rotation = rot;
                if (body != null) body.gameObject.SetActive(false);
            }
            else
            {
                if (body != null && !body.gameObject.activeSelf) body.gameObject.SetActive(true);
                float side = game.set.shoulder == 0 ? 0.45f : -0.45f;
                Vector3 pivot = pos + Vector3.up * (swim ? 0.6f : 1.55f);
                Vector3 want = pivot + rot * new Vector3(side, 0.1f, -2.7f);
                float g = ZTerrain.GroundAt(want.x, want.z) + 0.35f;
                if (want.y < g) want.y = g;
                cam.position = Vector3.Lerp(cam.position, want, 1f - Mathf.Exp(-dt * 18f));
                cam.rotation = rot;
            }
            var c = cam.GetComponent<Camera>();
            if (c != null) c.fieldOfView = Mathf.Lerp(52f, 78f, game.set.fov);
        }
    }
}
