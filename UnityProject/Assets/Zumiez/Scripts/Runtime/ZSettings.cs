// Zumiez for Unity - settings, items and survival stats (ports of the Settings, ItemInfo and Stats structs in
// Game/src/main.cpp). Settings persist in PlayerPrefs as JSON.
using System;
using UnityEngine;

namespace Zumiez
{
    [Serializable]
    public class ZSettings
    {
        public int preset = 3;       // 0 performance, 1 low, 2 medium, 3 high, 4 ultra
        public int shadows = 2;      // 0 off, 1 low, 2 high, 3 ultra
        public int view = 0;         // view distance: 450 m, 1 km, 2 km, 4.5 km
        public int fps = 1;          // 30 / 60 / 120
        public int grassQ = 2;       // 0 off .. 4 ultra
        public float sens = 0.5f; public int invertY = 0; public float joySize = 0.5f;
        public int fppDefault = 0;   // 0 third person (shoulder), 1 first person
        public int shoulder = 0;     // 0 right, 1 left
        public int dayLen = 1;       // 12 / 24 / 48 / 96 min per day
        public int startTime = 0;    // morning, noon, evening, night
        public int season = 0;       // 0 calendar, 1 spring, 2 summer, 3 autumn, 4 winter
        public int seasonLen = 1;    // 3 / 7 / 14 days
        public float fov = 0.5f; public int showFps = 0;
        public float volMaster = 0.8f, volAmb = 0.8f, volSfx = 0.8f;
        public int character = 0;

        public static readonly float[] DayMinutesTable = { 12f, 24f, 48f, 96f };
        public static readonly float[] ViewDist = { 450f, 1000f, 2000f, 4500f };
        public static readonly int[] SeasonDays = { 3, 7, 14 };
        public float DayMinutes => DayMinutesTable[Mathf.Clamp(dayLen, 0, 3)];

        const string Key = "zumiez.settings.v1";
        public static ZSettings Load()
        {
            var s = new ZSettings();
            if (PlayerPrefs.HasKey(Key)) { try { JsonUtility.FromJsonOverwrite(PlayerPrefs.GetString(Key), s); } catch { } }
            return s;
        }
        public void Save() { PlayerPrefs.SetString(Key, JsonUtility.ToJson(this)); PlayerPrefs.Save(); }

        public void Apply()
        {
            Application.targetFrameRate = fps == 0 ? 30 : fps == 1 ? 60 : 120;
            QualitySettings.vSyncCount = 0;
            QualitySettings.shadows = shadows == 0 ? ShadowQuality.Disable : ShadowQuality.All;
            QualitySettings.shadowResolution = shadows <= 1 ? ShadowResolution.Low : shadows == 2 ? ShadowResolution.High : ShadowResolution.VeryHigh;
            QualitySettings.shadowDistance = shadows <= 1 ? 40f : shadows == 2 ? 80f : 150f;
            AudioListener.volume = volMaster;
        }
    }

    public enum ItemId { None = 0, Water, Apple, Beans, Bandage, IceAxe, Count }

    public struct ItemInfo
    {
        public string name, desc; public int icon, stack;
        public ItemInfo(string n, string d, int i, int s) { name = n; desc = d; icon = i; stack = s; }
    }

    [Serializable] public struct Slot { public int id, n; }

    public static class ZItems
    {
        public static readonly ItemInfo[] Info =
        {
            new ItemInfo("", "", -1, 0),
            new ItemInfo("WATER BOTTLE", "Clean drinking water. +35% hydration.", 22, 3),
            new ItemInfo("APPLE", "Fresh and juicy. +15% food, +5% hydration.", 23, 5),
            new ItemInfo("CANNED BEANS", "Filling meal. +35% food.", 24, 3),
            new ItemInfo("BANDAGE", "Stops bleeding. Restores blood and health.", 25, 4),
            new ItemInfo("ICE AXE", "Hold it to climb slopes that are too steep to walk up.", 28, 1),
        };
        public const int Hotbar = 7, BagCols = 8, BagRows = 4, Bag = BagCols * BagRows;
        public static string UseVerb(int id) => id == (int)ItemId.Water ? "DRINK" : id == (int)ItemId.Apple || id == (int)ItemId.Beans ? "EAT" : id == (int)ItemId.Bandage ? "USE" : null;
    }

    [Serializable]
    public class ZStats
    {
        public float hydration = 1, food = 1, energy = 1, blood = 1, health = 1, temp = 36.8f;

        /// <summary>Port of UpdateStats() in main.cpp.</summary>
        public bool Update(float dt, float speed, bool swim, float dayLight, float posY, float wadeDepth)
        {
            bool run = speed > 2.4f, walk = speed > 0.3f;
            const float m = 1f / 60f;
            hydration -= dt * 0.012f * m * (run ? 3f : walk ? 1.4f : 1f);
            food -= dt * 0.008f * m * (run ? 2f : walk ? 1.3f : 1f);
            if (run) energy -= dt * 0.030f * m;
            else if (walk) energy -= dt * 0.008f * m;
            else if (food > 0.1f && hydration > 0.1f) energy += dt * 0.025f * m;
            float envT = Mathf.Lerp(12f, 24f, dayLight) - 18f * ZNoise.Smooth01((posY - 170f) / 80f);
            float target = 36.8f + (envT - 20f) * 0.09f + (run ? 0.7f : walk ? 0.2f : 0f);
            float rate = 90f;
            if (swim) { target = 31f; rate = 45f; }
            else if (wadeDepth > 0.3f) { target -= 2.5f * ZNoise.Smooth01(wadeDepth / 1.2f); rate = 70f; }
            temp += (target - temp) * Mathf.Clamp01(dt / rate);
            if (hydration > 0.3f && food > 0.3f) blood += dt * 0.02f * m;
            float hurt = 0;
            if (hydration <= 0f) hurt += 0.10f;
            if (food <= 0f) hurt += 0.06f;
            if (temp < 35f) hurt += 0.08f * (35f - temp);
            if (blood < 0.5f) hurt += 0.15f;
            if (hurt > 0) health -= dt * hurt * m;
            else if (hydration > 0.5f && food > 0.5f && blood > 0.8f) health += dt * 0.03f * m;
            hydration = Mathf.Clamp01(hydration); food = Mathf.Clamp01(food); energy = Mathf.Clamp01(energy);
            blood = Mathf.Clamp01(blood); health = Mathf.Clamp01(health); temp = Mathf.Clamp(temp, 30f, 41f);
            return health <= 0f;
        }

        public string Use(ref Slot s)
        {
            string msg = null;
            switch ((ItemId)s.id)
            {
                case ItemId.IceAxe: return "PUT IT IN THE HOTBAR AND TAP THE SLOT TO HOLD IT";
                case ItemId.Water: hydration = Mathf.Min(1f, hydration + 0.35f); msg = "DRANK WATER"; break;
                case ItemId.Apple: food = Mathf.Min(1f, food + 0.15f); hydration = Mathf.Min(1f, hydration + 0.05f); msg = "ATE AN APPLE"; break;
                case ItemId.Beans: food = Mathf.Min(1f, food + 0.35f); msg = "ATE CANNED BEANS"; break;
                case ItemId.Bandage: blood = Mathf.Min(1f, blood + 0.2f); health = Mathf.Min(1f, health + 0.12f); msg = "APPLIED A BANDAGE"; break;
                default: return null;
            }
            if (--s.n <= 0) s = default;
            return msg;
        }
    }
}
