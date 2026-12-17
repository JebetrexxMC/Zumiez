// Zumiez for Unity - time of day, seasons, sun / moon light, sky, fog and weather.
// Port of ComputeEnv(), SeasonWeights(), Overcast() and the weather cover / rain logic in Game/src/main.cpp,
// driving a Unity directional light, the procedural skybox, ambient trilight and fog.
using UnityEngine;
using static Zumiez.ZNoise;

namespace Zumiez
{
    public class ZEnvironment : MonoBehaviour
    {
        public static ZEnvironment I { get; private set; }

        public double hours = 8.0;            // game hours since the start (day 1 starts at 0)
        public float tod => (float)(hours % 24.0);
        public float cover = 0.3f;            // weather cover 0..1
        public float rain;                    // 0..1
        public float wetness;
        public Vector3 sunDir, moonDir;
        public float day, night, dusk;
        public readonly float[] season = new float[4];   // 0 spring, 1 summer, 2 autumn, 3 winter
        public float wind = 0.3f;

        Light sun, moon;
        Material sky;
        ParticleSystem rainFx;
        ZSettings set;
        Transform follow;

        public static readonly string[] SeasonNames = { "SPRING", "SUMMER", "AUTUMN", "WINTER" };

        public void Init(ZSettings s, Transform followTarget, Material skyMat)
        {
            I = this; set = s; follow = followTarget;
            hours = s.startTime == 0 ? 7.5 : s.startTime == 1 ? 12.0 : s.startTime == 2 ? 18.0 : 22.5;
            var sg = new GameObject("Sun"); sg.transform.SetParent(transform);
            sun = sg.AddComponent<Light>(); sun.type = LightType.Directional; sun.shadows = LightShadows.Soft; sun.shadowStrength = 0.9f;
            var mg = new GameObject("Moon"); mg.transform.SetParent(transform);
            moon = mg.AddComponent<Light>(); moon.type = LightType.Directional; moon.shadows = LightShadows.None; moon.color = new Color(0.32f, 0.38f, 0.55f);
            RenderSettings.sun = sun;
            sky = skyMat;
            if (sky != null) RenderSettings.skybox = sky;
            RenderSettings.ambientMode = UnityEngine.Rendering.AmbientMode.Trilight;
            RenderSettings.fog = true; RenderSettings.fogMode = FogMode.ExponentialSquared;
            BuildRain();
        }

        void BuildRain()
        {
            var go = new GameObject("Rain"); go.transform.SetParent(transform);
            rainFx = go.AddComponent<ParticleSystem>();
            var main = rainFx.main; main.startLifetime = 1.2f; main.startSpeed = 14f; main.startSize = 0.03f; main.maxParticles = 4000;
            main.simulationSpace = ParticleSystemSimulationSpace.World; main.startColor = new Color(0.75f, 0.8f, 0.9f, 0.5f);
            var sh = rainFx.shape; sh.shapeType = ParticleSystemShapeType.Box; sh.scale = new Vector3(40, 1, 40);
            go.transform.rotation = Quaternion.Euler(90, 0, 0);
            var em = rainFx.emission; em.rateOverTime = 0;
            var r = go.GetComponent<ParticleSystemRenderer>(); r.renderMode = ParticleSystemRenderMode.Stretch; r.lengthScale = 6f;
            r.sharedMaterial = ZWorld.MakeMaterial(new Color(0.7f, 0.75f, 0.85f, 0.35f), true);
        }

        void SeasonWeights()
        {
            for (int i = 0; i < 4; ++i) season[i] = 0;
            if (set.season > 0) { season[Mathf.Clamp(set.season - 1, 0, 3)] = 1f; return; }
            float L = ZSettings.SeasonDays[Mathf.Clamp(set.seasonLen, 0, 2)];
            double pos = System.Math.Max(0.0, hours / 24.0 - 1.0) / L;
            int i0 = (int)System.Math.Floor(pos); float f = (float)(pos - i0);
            int cur = (1 + i0) % 4, nxt = (2 + i0) % 4;
            float b = Smooth01((f - (1f - 1f / L)) * L);
            season[cur] += 1f - b; season[nxt] += b;
        }
        public int SeasonNow() { int k = 0; for (int i = 1; i < 4; ++i) if (season[i] > season[k]) k = i; return k; }

        float Overcast() => Smooth01((cover - 0.62f) / 0.33f);

        // slow smooth noise of the game clock (periods in hours) for the cloud cover
        static float ClockNoise(double hrs, double period, int seed)
        {
            double t = hrs / period; int i = (int)System.Math.Floor(t); float f = (float)(t - i);
            f = f * f * (3 - 2 * f);
            return Lerp(Hash2(i, seed), Hash2(i + 1, seed), f);
        }

        void Update()
        {
            if (set == null) return;
            float dt = Time.deltaTime;
            float dh = dt * 24f / (set.DayMinutes * 60f);
            hours += dh;
            SeasonWeights();
            // weather: cover from two smooth noises (7 h and 2.5 h), rain showers when it is dark and heavy
            float want = 0.62f * ClockNoise(hours, 7.0, 11) + 0.38f * ClockNoise(hours, 2.5, 23);
            want = Mathf.Clamp01(want * 1.15f - 0.05f + 0.15f * season[2] + 0.1f * season[3]);
            if (hours < 14.0) want = Mathf.Min(want, 0.42f);
            cover += (want - cover) * Mathf.Min(1f, dh * 0.7f);
            float rainWant = Smooth01((cover - 0.78f) / 0.12f);
            rain += (rainWant - rain) * Mathf.Min(1f, dh * 1.5f);
            wetness = Mathf.Clamp01(wetness + (rain > 0.2f ? dh * 1.2f : -dh * 0.25f));
            wind = 0.25f + 0.6f * cover;
            ComputeEnv();
            if (follow != null && rainFx != null)
            {
                rainFx.transform.position = follow.position + Vector3.up * 14f;
                var em = rainFx.emission; em.rateOverTime = rain * 3000f * (season[3] > 0.5f ? 0.3f : 1f);
            }
        }

        static Color C(float r, float g, float b) => new Color(r, g, b);
        static Color Mix(Color a, Color b, float t) => Color.LerpUnclamped(a, b, t);

        void ComputeEnv()
        {
            float h = (tod / 24f) * 2f * Mathf.PI - Mathf.PI;      // 0 at noon
            float tilt = Mathf.Deg2Rad * (32f - 4f * season[1] + 7f * season[2] + 16f * season[3] + 3f * season[0]);
            sunDir = (new Vector3(-Mathf.Sin(h), Mathf.Cos(h) * Mathf.Cos(tilt), Mathf.Cos(h) * Mathf.Sin(tilt)) + new Vector3(0, 0.04f, 0)).normalized;
            moonDir = new Vector3(Mathf.Sin(h) * 0.9f, -Mathf.Cos(h) * Mathf.Cos(tilt) + 0.08f, -Mathf.Cos(h) * Mathf.Sin(tilt) + 0.2f).normalized;
            float el = sunDir.y;
            day = Smooth01((el + 0.04f) / 0.30f);
            night = 1f - Smooth01((el + 0.12f) / 0.14f);
            dusk = Mathf.Exp(-(el * el) / (0.16f * 0.16f));
            Color sunDay = C(3.1f, 2.85f, 2.45f), sunLow = C(2.7f, 1.35f, 0.55f);
            float up = Smooth01((el + 0.02f) / 0.10f);
            Color lightCol = Mix(sunLow, sunDay, Smooth01(el / 0.35f)) * up;
            float moonUp = Smooth01((-el - 0.02f) / 0.10f) * Smooth01(moonDir.y / 0.15f);
            Color skyC = Mix(Mix(C(0.020f, 0.028f, 0.050f), C(0.30f, 0.26f, 0.30f), Smooth01((el + 0.15f) / 0.15f)), C(0.36f, 0.46f, 0.62f), Smooth01(el / 0.3f));
            Color gnd = Mix(C(0.010f, 0.010f, 0.012f), C(0.16f, 0.15f, 0.11f), day);
            Color fog = Mix(Mix(C(0.020f, 0.028f, 0.050f), C(0.80f, 0.50f, 0.36f), Smooth01((el + 0.15f) / 0.15f)), C(0.60f, 0.68f, 0.80f), Smooth01((el - 0.02f) / 0.22f));
            fog = Mix(fog, C(0.80f, 0.50f, 0.36f), dusk * 0.35f * day);
            float r = Mathf.Max(Smooth01(rain), Overcast() * 0.55f);
            float shadowW = up;
            if (r > 0f)
            {
                Color grey = C(0.30f, 0.32f, 0.35f) * (0.12f + 0.88f * day);
                lightCol *= 1f - 0.82f * r; shadowW *= 1f - r;
                skyC = Mix(skyC, grey * 1.1f, r * 0.8f);
                fog = Mix(fog, grey * 1.2f, r * 0.85f);
            }
            // the engine works in linear HDR (sun ~3); Unity's light intensity carries the scale
            float sunI = Mathf.Max(lightCol.r, Mathf.Max(lightCol.g, lightCol.b));
            sun.color = sunI > 1e-4f ? lightCol / sunI : Color.black;
            sun.intensity = sunI * 0.42f;
            sun.shadowStrength = Mathf.Clamp01(shadowW) * 0.9f;
            sun.transform.rotation = Quaternion.LookRotation(-new Vector3(sunDir.x, Mathf.Max(sunDir.y, 0.08f), sunDir.z));
            sun.enabled = el > -0.04f;
            moon.intensity = moonUp * 0.35f * (1f - r * 0.7f);
            moon.transform.rotation = Quaternion.LookRotation(-moonDir);
            moon.enabled = moonUp > 0.01f;
            RenderSettings.ambientSkyColor = skyC * 1.2f;
            RenderSettings.ambientEquatorColor = Mix(skyC, fog, 0.5f);
            RenderSettings.ambientGroundColor = gnd;
            RenderSettings.fogColor = fog;
            float viewD = ZSettings.ViewDist[Mathf.Clamp(set.view, 0, 3)];
            RenderSettings.fogDensity = (1.6f / viewD) * (1f + 1.5f * r);
            if (sky != null)
            {
                if (sky.HasProperty("_SunSize")) sky.SetFloat("_SunSize", 0.035f);
                if (sky.HasProperty("_AtmosphereThickness")) sky.SetFloat("_AtmosphereThickness", Mathf.Lerp(1.0f, 1.6f, dusk) * (1f + 0.4f * r));
                if (sky.HasProperty("_SkyTint")) sky.SetColor("_SkyTint", Mix(C(0.5f, 0.5f, 0.5f), C(0.35f, 0.36f, 0.38f), r));
                if (sky.HasProperty("_GroundColor")) sky.SetColor("_GroundColor", fog);
                if (sky.HasProperty("_Exposure")) sky.SetFloat("_Exposure", Mathf.Lerp(0.08f, 1.25f, day) * (1f - 0.45f * r));
            }
            var cam = Camera.main;
            if (cam != null) cam.backgroundColor = fog;
        }
    }
}
