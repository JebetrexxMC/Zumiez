// Zumiez for Unity - game audio (port of gameaudio.inl): ambience loops (wind, grass, beach surf, rain, underwater),
// 22-surface footsteps / runs, splashes, eat / drink, and daytime bird calls. Clips are the engine's generated .ogg
// files (Tools/audio/make_sounds.py) in Resources/Audio.
using System.Collections.Generic;
using UnityEngine;
using static Zumiez.ZNoise;

namespace Zumiez
{
    public class ZAudio : MonoBehaviour
    {
        readonly Dictionary<string, AudioClip> clips = new Dictionary<string, AudioClip>();
        readonly Dictionary<string, AudioSource> loops = new Dictionary<string, AudioSource>();
        AudioSource oneShot;
        ZGame game;
        float birdT = 4f, shoreScanT, shoreDist = 999f;
        int stepVar;

        static readonly string[] Loops = { "amb_wind_calm", "amb_wind_strong", "amb_grass", "amb_beach", "amb_surf_far", "amb_rain", "amb_underwater" };

        public void Init(ZGame g)
        {
            game = g;
            foreach (var c in Resources.LoadAll<AudioClip>("Audio")) clips[c.name] = c;
            foreach (var n in Loops)
            {
                var s = gameObject.AddComponent<AudioSource>();
                s.clip = Get(n); s.loop = true; s.volume = 0; s.spatialBlend = 0;
                if (s.clip != null) s.Play();
                loops[n] = s;
            }
            oneShot = gameObject.AddComponent<AudioSource>(); oneShot.spatialBlend = 0;
        }

        AudioClip Get(string n) => clips.TryGetValue(n, out var c) ? c : null;

        public void Play(string name, Vector3 at, float vol = 1f)
        {
            var c = Get(name);
            if (c == null) return;
            oneShot.PlayOneShot(c, vol * game.set.volSfx);
        }

        /// <summary>Surface under a point (subset of the 22 surfaces of gameaudio.inl Surface()).</summary>
        public string Surface(Vector3 p)
        {
            var env = ZEnvironment.I;
            float h = ZTerrain.GroundAt(p.x, p.z);
            float depth = -h;
            if (depth > 0.55f) return "wade";
            if (depth > 0.05f) return "shallow";
            var n = ZTerrain.NormalAt(p.x, p.z);
            bool wet = env != null && env.wetness > 0.35f;
            bool winter = env != null && env.season[3] > 0.5f;
            if (winter || h > 58f) return h > 62f ? "deepsnow" : "snow";
            if (h < 1.6f) return wet || h < 0.6f ? "wetsand" : "sand";
            if (ZTerrain.RiverDist(p.x, p.z) < 1.5f) return "pebbles";
            if (n.y < 0.8f) return wet ? "wetrock" : n.y < 0.7f ? "scree" : "rock";
            float patch = Fbm(p.x * 0.05f, p.z * 0.05f, 2);
            if (wet) return patch > 0.2f ? "mud" : "puddle";
            if (env != null && env.season[2] > 0.5f) return "drygrass";
            return patch > 0.25f ? "dirt" : patch < -0.25f ? "tallgrass" : patch < -0.1f ? "moss" : "grass";
        }

        public void Step(Vector3 p, bool run)
        {
            string s = Surface(p);
            stepVar = (stepVar + 1 + Random.Range(0, 2)) % 3;
            Play((run ? "run_" : "step_") + s + "_" + stepVar, p, run ? 0.8f : 0.55f);
        }

        void Update()
        {
            if (game == null || game.player == null) return;
            var env = ZEnvironment.I;
            Vector3 p = game.player.pos;
            float dt = Time.deltaTime;
            bool under = game.player.swim && game.player.dive && p.y < -1.8f;
            shoreScanT -= dt;
            if (shoreScanT <= 0f)
            {   // ScanShore(): nearest water line within 120 m
                shoreScanT = 0.5f; shoreDist = 999f;
                for (int r = 4; r <= 120 && shoreDist > 900f; r += 8)
                    for (int k = 0; k < 16; ++k)
                    {
                        float a = k * Mathf.PI / 8f;
                        if (ZTerrain.GroundAt(p.x + Mathf.Cos(a) * r, p.z + Mathf.Sin(a) * r) < 0f) { shoreDist = r; break; }
                    }
                if (ZTerrain.GroundAt(p.x, p.z) < 0f) shoreDist = 0f;
            }
            float amb = game.set.volAmb, alt = Smooth01((p.y - 25f) / 35f);
            float cover = env != null ? env.cover : 0.3f, rain = env != null ? env.rain : 0f, day = env != null ? env.day : 1f;
            Set("amb_wind_calm", (0.25f + 0.2f * (1f - alt)) * amb * (under ? 0 : 1), dt);
            Set("amb_wind_strong", Mathf.Clamp01(alt * 0.6f + cover * 0.25f + rain * 0.3f) * 0.6f * amb * (under ? 0 : 1), dt);
            Set("amb_grass", 0.26f * (env != null ? env.wind : 0.3f) * amb * (p.y > 2f && !under ? 1 : 0), dt);
            Set("amb_beach", (1f - Smooth01(shoreDist / 70f)) * 0.8f * amb * (under ? 0.2f : 1), dt);
            Set("amb_surf_far", (1f - Smooth01(shoreDist / 400f)) * 0.35f * amb * (under ? 0 : 1), dt);
            Set("amb_rain", Smooth01(rain) * 0.7f * amb * (under ? 0.15f : 1), dt);
            Set("amb_underwater", under ? 0.7f * amb : 0f, dt);
            birdT -= dt;
            if (birdT <= 0f)
            {
                birdT = Random.Range(3f, 11f);
                if (day > 0.5f && rain < 0.3f && !under)
                {
                    string n = shoreDist < 60f ? "gull_" + Random.Range(0, 4) : Random.value < 0.15f ? "raven_" + Random.Range(0, 2) : Random.value < 0.5f ? "bird_song_" + Random.Range(0, 5) : "bird_chirp_" + Random.Range(0, 4);
                    Play(n, p, 0.35f);
                }
            }
        }

        void Set(string n, float v, float dt)
        {
            if (!loops.TryGetValue(n, out var s)) return;
            s.volume = Mathf.MoveTowards(s.volume, v, dt * 0.8f);
        }
    }
}
