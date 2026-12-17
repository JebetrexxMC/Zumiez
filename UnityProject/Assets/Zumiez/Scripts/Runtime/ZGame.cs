// Zumiez for Unity - the game: bootstraps itself into any scene, runs the screens (menu, character select, settings,
// loading, game, pause, inventory), the survival loop, items, saves and the touch / keyboard input.
// Mirrors the Screen flow and App state of Game/src/main.cpp. UI is immediate mode (IMGUI), like ui.cpp.
using System;
using System.Collections;
using System.Collections.Generic;
using UnityEngine;

namespace Zumiez
{
    public enum Screen { Menu, CharSelect, Settings, Loading, Game, Pause, Inventory }

    public class ZGame : MonoBehaviour
    {
        public const string Version = "v0.13.0-unity";
        public static readonly (string file, string name, string desc, bool female)[] Roster =
        {
            ("Marcus", "MARCUS", "Mechanic. Work jacket, cargo pants.", false),
            ("Aiko", "AIKO", "Student. Casual suit, bob haircut.", true),
            ("Dante", "DANTE", "Musician. Striped shirt, denim.", false),
            ("Elena", "ELENA", "Runner. Sportswear, ponytail.", true),
        };

        public ZSettings set;
        public ZStats stats = new ZStats();
        public Slot[] hotbar = new Slot[ZItems.Hotbar];
        public Slot[] bag = new Slot[ZItems.Bag];
        public ZWorld world; public ZPlayer player; public ZEnvironment env; public ZAudio audio;
        public Screen screen = Screen.Menu;
        Screen settingsBack = Screen.Menu;
        Camera cam;
        string toast; float toastT;
        bool worldBuilt;
        struct Drop { public int id, n; public Vector3 p; public GameObject go; }
        readonly List<Drop> drops = new List<Drop>();
        int nearDrop = -1;
        Texture2D white, icons, loadingTex;
        Font font;
        GUIStyle label, button, title;
        float fpsAvg = 60f;
        Vector2 settingsScroll;

        // touch input
        int joyId = -1, lookId = -1; Vector2 joyBase, joyPos, lookLast;

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
        static void Boot()
        {
            if (FindAnyObjectByType<ZGame>() != null) return;
            var go = new GameObject("Zumiez");
            go.AddComponent<ZGame>();
        }

        void Awake()
        {
            DontDestroyOnLoad(gameObject);
            set = ZSettings.Load(); set.Apply();
            Input.multiTouchEnabled = true;
            UnityEngine.Screen.sleepTimeout = SleepTimeout.NeverSleep;
            cam = Camera.main;
            if (cam == null) { var cg = new GameObject("Main Camera"); cg.tag = "MainCamera"; cam = cg.AddComponent<Camera>(); cg.AddComponent<AudioListener>(); }
            cam.nearClipPlane = 0.08f; cam.farClipPlane = 6000f;
            cam.clearFlags = CameraClearFlags.SolidColor; cam.backgroundColor = Color.black;   // the menu sits on an empty black background
            white = Texture2D.whiteTexture;
            icons = Resources.Load<Texture2D>("UI/icons");
            loadingTex = Resources.Load<Texture2D>("UI/loading");
            font = Resources.Load<Font>("UI/Oswald");
            audio = gameObject.AddComponent<ZAudio>();
        }

        public void Toast(string s) { if (toast != s || toastT < 1.5f) { toast = s; toastT = 2.2f; } }

        // ------------------------------------------------------------------ flow
        void StartGame(bool continueSave)
        {
            screen = Screen.Loading;
            StartCoroutine(LoadWorld(continueSave));
        }

        IEnumerator LoadWorld(bool continueSave)
        {
            if (!worldBuilt)
            {
                world = new GameObject("World").AddComponent<ZWorld>();
                yield return world.Build();
                env = new GameObject("Environment").AddComponent<ZEnvironment>();
                worldBuilt = true;
            }
            if (player != null) Destroy(player.gameObject);
            var pg = new GameObject("Player");
            player = pg.AddComponent<ZPlayer>();
            GameObject model = LoadCharacter(set.character);
            Vector3 spawn = FindSpawn();
            player.Init(this, model, cam.transform, spawn);
            env.Init(set, pg.transform, Resources.Load<Material>("Materials/ZSky"));
            cam.clearFlags = CameraClearFlags.Skybox;
            stats = new ZStats(); hotbar = new Slot[ZItems.Hotbar]; bag = new Slot[ZItems.Bag];
            GiveItem((int)ItemId.Water, 2); GiveItem((int)ItemId.Apple, 2); GiveItem((int)ItemId.Bandage, 1);
            if (continueSave) LoadSave();
            SpawnDrops();
            audio.Init(this);
            screen = Screen.Game;
            Toast("WELCOME TO CHUKOTKA");
        }

        GameObject LoadCharacter(int idx)
        {
            idx = Mathf.Clamp(idx, 0, Roster.Length - 1);
            var prefab = Resources.Load<GameObject>("Characters/" + Roster[idx].file);
            if (prefab != null) return Instantiate(prefab);
            Debug.LogWarning("Zumiez: character model " + Roster[idx].file + " not imported (needs glTFast); using a simple body");
            return ZMeshes.FallbackBody(new Color(0.3f + 0.15f * idx, 0.35f, 0.45f));
        }

        static Vector3 FindSpawn()
        {
            for (int r = 0; r < 400; r += 6)
                for (int k = 0; k < 24; ++k)
                {
                    float a = k * Mathf.PI / 12f, x = Mathf.Cos(a) * r, z = Mathf.Sin(a) * r;
                    float h = ZTerrain.GroundAt(x, z);
                    if (h > 2.5f && ZTerrain.RiverDist(x, z) > 6f && ZTerrain.NormalAt(x, z).y > 0.9f) return new Vector3(x, h, z);
                }
            return new Vector3(0, ZTerrain.GroundAt(0, 0), 0);
        }

        void SpawnDrops()
        {
            foreach (var d in drops) if (d.go != null) Destroy(d.go);
            drops.Clear();
            var rnd = new System.Random(1234);
            int[] kinds = { 1, 1, 2, 2, 2, 3, 3, 4, 5 };
            for (int i = 0; i < 40; ++i)
            {
                float a = (float)rnd.NextDouble() * Mathf.PI * 2f, r = 6f + (float)rnd.NextDouble() * 260f;
                float x = player.pos.x + Mathf.Cos(a) * r, z = player.pos.z + Mathf.Sin(a) * r;
                float h = ZTerrain.GroundAt(x, z);
                if (h < 0.5f) continue;
                int id = i == 0 ? (int)ItemId.IceAxe : kinds[rnd.Next(kinds.Length)];
                if (i == 0) { x = player.pos.x + 3f; z = player.pos.z + 2f; h = ZTerrain.GroundAt(x, z); }
                var go = GameObject.CreatePrimitive(id == (int)ItemId.IceAxe ? PrimitiveType.Cylinder : PrimitiveType.Cube);
                Destroy(go.GetComponent<Collider>());
                go.name = "Item_" + ZItems.Info[id].name;
                go.transform.position = new Vector3(x, h + 0.12f, z);
                go.transform.localScale = id == (int)ItemId.IceAxe ? new Vector3(0.05f, 0.4f, 0.05f) : Vector3.one * 0.18f;
                if (id == (int)ItemId.IceAxe) go.transform.rotation = Quaternion.Euler(90, 0, 0);
                Color c = id == 1 ? new Color(0.3f, 0.55f, 0.9f) : id == 2 ? new Color(0.8f, 0.12f, 0.1f) : id == 3 ? new Color(0.7f, 0.6f, 0.35f) : id == 4 ? Color.white : new Color(0.15f, 0.15f, 0.18f);
                go.GetComponent<Renderer>().sharedMaterial = ZWorld.MakeMaterial(c);
                drops.Add(new Drop { id = id, n = 1, p = go.transform.position, go = go });
            }
        }

        public int GiveItem(int id, int n)
        {
            for (int pass = 0; pass < 2 && n > 0; ++pass)
                for (int i = 0; i < ZItems.Hotbar + ZItems.Bag && n > 0; ++i)
                {
                    ref Slot sl = ref (i < ZItems.Hotbar ? ref hotbar[i] : ref bag[i - ZItems.Hotbar]);
                    int stack = ZItems.Info[id].stack;
                    if (pass == 0 && sl.id == id && sl.n < stack) { int mv = Math.Min(n, stack - sl.n); sl.n += mv; n -= mv; }
                    if (pass == 1 && sl.id == 0) { int mv = Math.Min(n, stack); sl.id = id; sl.n = mv; n -= mv; }
                }
            return n;
        }

        void PickUp()
        {
            if (nearDrop < 0 || nearDrop >= drops.Count) return;
            var d = drops[nearDrop];
            int left = GiveItem(d.id, d.n);
            if (left == d.n) { Toast("INVENTORY FULL"); return; }
            Toast("TOOK " + ZItems.Info[d.id].name);
            audio.Play("ui_select", player.pos);
            if (left > 0) { d.n = left; drops[nearDrop] = d; } else { Destroy(d.go); drops.RemoveAt(nearDrop); }
            nearDrop = -1;
        }

        void UseSlot(ref Slot s)
        {
            if (s.id <= 0 || player.dead) return;
            int id = s.id;
            string msg = stats.Use(ref s);
            if (msg != null) Toast(msg);
            if (id == (int)ItemId.Water) audio.Play("drink_" + UnityEngine.Random.Range(0, 2), player.pos);
            if (id == (int)ItemId.Apple || id == (int)ItemId.Beans) audio.Play("eat_" + UnityEngine.Random.Range(0, 2), player.pos);
        }

        // ------------------------------------------------------------------ save
        [Serializable] class SaveData { public Vector3 pos; public float yaw; public double hours; public ZStats stats; public Slot[] hotbar, bag; public int character; }
        const string SaveKey = "zumiez.save.v1";
        public bool HasSave => PlayerPrefs.HasKey(SaveKey);
        void Save()
        {
            if (player == null) return;
            var s = new SaveData { pos = player.pos, yaw = player.yaw, hours = env.hours, stats = stats, hotbar = hotbar, bag = bag, character = set.character };
            PlayerPrefs.SetString(SaveKey, JsonUtility.ToJson(s)); PlayerPrefs.Save();
        }
        void LoadSave()
        {
            try
            {
                var s = JsonUtility.FromJson<SaveData>(PlayerPrefs.GetString(SaveKey));
                if (s == null) return;
                player.pos = s.pos; player.yaw = s.yaw; player.camYaw = s.yaw; env.hours = s.hours;
                if (s.stats != null) stats = s.stats;
                if (s.hotbar != null && s.hotbar.Length == ZItems.Hotbar) hotbar = s.hotbar;
                if (s.bag != null && s.bag.Length == ZItems.Bag) bag = s.bag;
            }
            catch (Exception e) { Debug.LogWarning("Zumiez: save not loaded: " + e.Message); }
        }
        void OnApplicationPause(bool p) { if (p && screen == Screen.Game) Save(); }
        void OnApplicationQuit() { if (player != null) Save(); }

        // ------------------------------------------------------------------ frame
        void Update()
        {
            float dt = Mathf.Min(Time.deltaTime, 0.1f);
            fpsAvg = Mathf.Lerp(fpsAvg, 1f / Mathf.Max(1e-4f, Time.unscaledDeltaTime), 0.05f);
            if (toastT > 0) toastT -= dt;
            if (Input.GetKeyDown(KeyCode.Escape))
            {
                if (screen == Screen.Game) screen = Screen.Pause;
                else if (screen == Screen.Pause || screen == Screen.Inventory) screen = Screen.Game;
                else if (screen == Screen.Settings) { set.Save(); screen = settingsBack; }
                else if (screen == Screen.CharSelect) screen = Screen.Menu;
            }
            if (screen == Screen.Game || screen == Screen.Inventory || screen == Screen.Pause)
            {
                Time.timeScale = screen == Screen.Pause ? 0f : 1f;
                if (screen == Screen.Game) GatherInput();
                else { player.move = Vector2.zero; player.look = Vector2.zero; }
                if (screen != Screen.Pause)
                {
                    player.Tick(dt);
                    float wade = -ZTerrain.GroundAt(player.pos.x, player.pos.z);
                    if (!player.dead && stats.Update(dt, player.speed, player.swim, env.day, player.pos.y, wade)) { player.dead = true; Toast("YOU DIED"); }
                    if (player.swim && player.dive && player.pos.y < -2.2f && player.stamina <= 0.01f) stats.health -= dt * 0.06f;
                    nearDrop = -1; float best = 1.6f;
                    for (int i = 0; i < drops.Count; ++i) { float d = Vector3.Distance(drops[i].p, player.pos); if (d < best) { best = d; nearDrop = i; } }
                }
            }
            else Time.timeScale = 1f;
        }

        void GatherInput()
        {
            Vector2 mv = Vector2.zero;
            if (Input.GetKey(KeyCode.W)) mv.y += 1; if (Input.GetKey(KeyCode.S)) mv.y -= 1;
            if (Input.GetKey(KeyCode.D)) mv.x += 1; if (Input.GetKey(KeyCode.A)) mv.x -= 1;
            bool keys = mv.sqrMagnitude > 0;
            if (keys) mv = mv.normalized * (Input.GetKey(KeyCode.LeftShift) ? 1f : 0.8f);
            player.runHeld = Input.GetKey(KeyCode.LeftShift);
            if (Input.GetMouseButton(1)) player.look += new Vector2(Input.GetAxisRaw("Mouse X"), Input.GetAxisRaw("Mouse Y")) * 12f;
            if (Input.GetKeyDown(KeyCode.V)) player.fpp = !player.fpp;
            if (Input.GetKeyDown(KeyCode.E)) PickUp();
            if (Input.GetKeyDown(KeyCode.Tab)) screen = Screen.Inventory;
            if (Input.GetKey(KeyCode.C)) player.dive = player.swim; else if (Input.GetKey(KeyCode.Space)) player.dive = false;
            for (int i = 0; i < ZItems.Hotbar; ++i) if (Input.GetKeyDown(KeyCode.Alpha1 + i)) SelectHotbar(i);

            // touch: left half = floating joystick, right half = drag to look (buttons are handled by the GUI)
            float S = UScale, W = UnityEngine.Screen.width;
            float joyR = (110f + 80f * set.joySize) * S;
            for (int t = 0; t < Input.touchCount; ++t)
            {
                Touch tc = Input.GetTouch(t);
                Vector2 p = tc.position;
                if (tc.phase == TouchPhase.Began)
                {
                    if (OverButton(p)) continue;
                    if (p.x < W * 0.42f && joyId < 0) { joyId = tc.fingerId; joyBase = p; joyPos = p; }
                    else if (lookId < 0) { lookId = tc.fingerId; lookLast = p; }
                }
                else if (tc.fingerId == joyId)
                {
                    joyPos = p;
                    if (tc.phase == TouchPhase.Ended || tc.phase == TouchPhase.Canceled) joyId = -1;
                    else if ((joyPos - joyBase).magnitude > joyR) joyBase = joyPos - (joyPos - joyBase).normalized * joyR;   // floating stick
                }
                else if (tc.fingerId == lookId)
                {
                    player.look += p - lookLast; lookLast = p;
                    if (tc.phase == TouchPhase.Ended || tc.phase == TouchPhase.Canceled) lookId = -1;
                }
            }
            if (joyId >= 0) mv = Vector2.ClampMagnitude((joyPos - joyBase) / joyR, 1f);
            player.move = mv;
        }

        void SelectHotbar(int i)
        {
            if (hotbar[i].id == (int)ItemId.IceAxe || hotbar[i].id == 0) player.heldItem = player.heldItem == i ? -1 : i;
            else UseSlot(ref hotbar[i]);
            audio.Play("ui_click", player.pos, 0.5f);
        }

        // ------------------------------------------------------------------ UI
        float UScale => UnityEngine.Screen.height / 1080f;
        readonly List<Rect> buttonRects = new List<Rect>();
        bool OverButton(Vector2 touch) { var p = new Vector2(touch.x, UnityEngine.Screen.height - touch.y); foreach (var r in buttonRects) if (r.Contains(p)) return true; return false; }

        void Styles()
        {
            float S = UScale;
            label = new GUIStyle(GUI.skin.label) { font = font, fontSize = Mathf.RoundToInt(30 * S), normal = { textColor = Color.white }, alignment = TextAnchor.MiddleLeft };
            button = new GUIStyle(GUI.skin.button) { font = font, fontSize = Mathf.RoundToInt(32 * S), alignment = TextAnchor.MiddleCenter };
            button.normal.background = Solid(new Color(1, 1, 1, 0.08f)); button.hover.background = Solid(new Color(1, 1, 1, 0.18f)); button.active.background = Solid(new Color(1, 1, 1, 0.3f));
            button.normal.textColor = button.hover.textColor = button.active.textColor = Color.white;
            title = new GUIStyle(label) { fontSize = Mathf.RoundToInt(96 * S), alignment = TextAnchor.MiddleCenter };
        }
        readonly Dictionary<Color, Texture2D> solids = new Dictionary<Color, Texture2D>();
        Texture2D Solid(Color c) { if (!solids.TryGetValue(c, out var t)) { t = new Texture2D(1, 1); t.SetPixel(0, 0, c); t.Apply(); solids[c] = t; } return t; }
        void Box(Rect r, Color c) { var o = GUI.color; GUI.color = c; GUI.DrawTexture(r, white); GUI.color = o; }
        bool Btn(Rect r, string s) { buttonRects.Add(r); return GUI.Button(r, s, button); }

        void OnGUI()
        {
            if (label == null) Styles();
            if (Event.current.type == EventType.Layout) buttonRects.Clear();
            float S = UScale, W = UnityEngine.Screen.width, H = UnityEngine.Screen.height;
            switch (screen)
            {
                case Screen.Menu: MenuGUI(S, W, H); break;
                case Screen.CharSelect: CharGUI(S, W, H); break;
                case Screen.Settings: SettingsGUI(S, W, H); break;
                case Screen.Loading: LoadingGUI(S, W, H); break;
                case Screen.Game: HudGUI(S, W, H); break;
                case Screen.Pause: HudGUI(S, W, H); PauseGUI(S, W, H); break;
                case Screen.Inventory: InventoryGUI(S, W, H); break;
            }
            if (toastT > 0 && !string.IsNullOrEmpty(toast) && screen != Screen.Menu)
            {
                var st = new GUIStyle(label) { alignment = TextAnchor.MiddleCenter, fontSize = Mathf.RoundToInt(34 * S) };
                var o = GUI.color; GUI.color = new Color(1, 1, 1, Mathf.Clamp01(toastT * 2f));
                GUI.Label(new Rect(0, H * 0.28f, W, 60 * S), toast, st); GUI.color = o;
            }
            if (set.showFps != 0) GUI.Label(new Rect(20 * S, 10 * S, 300 * S, 40 * S), $"{fpsAvg:0} FPS", label);
        }

        void MenuGUI(float S, float W, float H)
        {
            Box(new Rect(0, 0, W, H), Color.black);
            GUI.Label(new Rect(0, H * 0.14f, W, 140 * S), "ZUMIEZ", title);
            float bw = 520 * S, bh = 86 * S, x = (W - bw) * 0.5f, y = H * 0.40f;
            if (HasSave && Btn(new Rect(x, y, bw, bh), "CONTINUE")) StartGame(true);
            if (HasSave) y += bh + 18 * S;
            if (Btn(new Rect(x, y, bw, bh), "NEW GAME")) { PlayerPrefs.DeleteKey(SaveKey); StartGame(false); }
            y += bh + 18 * S;
            if (Btn(new Rect(x, y, bw, bh), "CHARACTER: " + Roster[Mathf.Clamp(set.character, 0, 3)].name)) screen = Screen.CharSelect;
            y += bh + 18 * S;
            if (Btn(new Rect(x, y, bw, bh), "SETTINGS")) { settingsBack = Screen.Menu; screen = Screen.Settings; }
            y += bh + 18 * S;
            if (Btn(new Rect(x, y, bw, bh), "QUIT")) Application.Quit();
            var dim = new GUIStyle(label) { alignment = TextAnchor.LowerRight, normal = { textColor = new Color(1, 1, 1, 0.5f) } };
            GUI.Label(new Rect(0, H - 70 * S, W - 40 * S, 50 * S), Version + "  (Unity " + Application.unityVersion + ")", dim);
        }

        readonly Dictionary<int, Texture2D> portraits = new Dictionary<int, Texture2D>();
        void CharGUI(float S, float W, float H)
        {
            Box(new Rect(0, 0, W, H), Color.black);
            GUI.Label(new Rect(0, 40 * S, W, 100 * S), "CHOOSE YOUR SURVIVOR", new GUIStyle(title) { fontSize = Mathf.RoundToInt(56 * S) });
            float cw = Mathf.Min(380 * S, (W - 100 * S) / 4f), ch = cw * 1.5f, x0 = (W - cw * 4 - 30 * S * 3) * 0.5f;
            for (int i = 0; i < Roster.Length; ++i)
            {
                if (!portraits.ContainsKey(i)) portraits[i] = Resources.Load<Texture2D>("Characters/" + Roster[i].file);
                var r = new Rect(x0 + i * (cw + 30 * S), 170 * S, cw, ch);
                Box(r, set.character == i ? new Color(1, 1, 1, 0.25f) : new Color(1, 1, 1, 0.07f));
                if (portraits[i] != null) GUI.DrawTexture(new Rect(r.x + 10 * S, r.y + 10 * S, r.width - 20 * S, r.height - 130 * S), portraits[i], ScaleMode.ScaleAndCrop);
                GUI.Label(new Rect(r.x + 16 * S, r.yMax - 116 * S, r.width, 50 * S), Roster[i].name, label);
                GUI.Label(new Rect(r.x + 16 * S, r.yMax - 66 * S, r.width - 20 * S, 60 * S), Roster[i].desc, new GUIStyle(label) { fontSize = Mathf.RoundToInt(20 * S), wordWrap = true });
                buttonRects.Add(r);
                if (GUI.Button(r, GUIContent.none, GUIStyle.none)) { set.character = i; set.Save(); }
            }
            if (Btn(new Rect((W - 400 * S) * 0.5f, H - 130 * S, 400 * S, 86 * S), "BACK")) screen = Screen.Menu;
        }

        void Choice(ref float y, float S, float W, string name, ref int v, string[] opts)
        {
            GUI.Label(new Rect(W * 0.18f, y, W * 0.35f, 64 * S), name, label);
            if (Btn(new Rect(W * 0.55f, y, 70 * S, 64 * S), "<")) v = (v + opts.Length - 1) % opts.Length;
            GUI.Label(new Rect(W * 0.55f + 80 * S, y, W * 0.18f, 64 * S), opts[Mathf.Clamp(v, 0, opts.Length - 1)], new GUIStyle(label) { alignment = TextAnchor.MiddleCenter });
            if (Btn(new Rect(W * 0.55f + 90 * S + W * 0.18f, y, 70 * S, 64 * S), ">")) v = (v + 1) % opts.Length;
            y += 76 * S;
        }
        void Slider(ref float y, float S, float W, string name, ref float v)
        {
            GUI.Label(new Rect(W * 0.18f, y, W * 0.35f, 64 * S), name, label);
            v = GUI.HorizontalSlider(new Rect(W * 0.55f, y + 26 * S, W * 0.18f + 160 * S, 30 * S), v, 0f, 1f);
            buttonRects.Add(new Rect(W * 0.55f, y, W * 0.18f + 160 * S, 64 * S));
            y += 76 * S;
        }

        void SettingsGUI(float S, float W, float H)
        {
            Box(new Rect(0, 0, W, H), screen == Screen.Settings && settingsBack == Screen.Pause ? new Color(0, 0, 0, 0.85f) : Color.black);
            GUI.Label(new Rect(0, 30 * S, W, 90 * S), "SETTINGS", new GUIStyle(title) { fontSize = Mathf.RoundToInt(56 * S) });
            var view = new Rect(0, 130 * S, W, H - 280 * S);
            settingsScroll = GUI.BeginScrollView(view, settingsScroll, new Rect(0, 0, W - 30, 1500 * S));
            float y = 0;
            Choice(ref y, S, W, "GRAPHICS PRESET", ref set.preset, new[] { "PERFORMANCE", "LOW", "MEDIUM", "HIGH", "ULTRA" });
            Choice(ref y, S, W, "SHADOWS", ref set.shadows, new[] { "OFF", "LOW", "HIGH", "ULTRA" });
            Choice(ref y, S, W, "VIEW DISTANCE", ref set.view, new[] { "450 M", "1 KM", "2 KM", "4.5 KM" });
            Choice(ref y, S, W, "FRAME RATE", ref set.fps, new[] { "30 FPS", "60 FPS", "120 FPS" });
            Choice(ref y, S, W, "GRASS", ref set.grassQ, new[] { "OFF", "LOW", "MEDIUM", "HIGH", "ULTRA" });
            Choice(ref y, S, W, "CAMERA", ref set.fppDefault, new[] { "THIRD PERSON", "FIRST PERSON" });
            Choice(ref y, S, W, "SHOULDER", ref set.shoulder, new[] { "RIGHT", "LEFT" });
            Choice(ref y, S, W, "INVERT LOOK", ref set.invertY, new[] { "OFF", "ON" });
            Slider(ref y, S, W, "LOOK SENSITIVITY", ref set.sens);
            Slider(ref y, S, W, "JOYSTICK SIZE", ref set.joySize);
            Slider(ref y, S, W, "FIELD OF VIEW", ref set.fov);
            Choice(ref y, S, W, "DAY LENGTH", ref set.dayLen, new[] { "12 MIN", "24 MIN", "48 MIN", "96 MIN" });
            Choice(ref y, S, W, "START TIME", ref set.startTime, new[] { "MORNING", "NOON", "EVENING", "NIGHT" });
            Choice(ref y, S, W, "SEASON", ref set.season, new[] { "CHANGING", "SPRING", "SUMMER", "AUTUMN", "WINTER" });
            Choice(ref y, S, W, "SEASON LENGTH", ref set.seasonLen, new[] { "3 DAYS", "7 DAYS", "14 DAYS" });
            Slider(ref y, S, W, "MASTER VOLUME", ref set.volMaster);
            Slider(ref y, S, W, "AMBIENCE", ref set.volAmb);
            Slider(ref y, S, W, "EFFECTS", ref set.volSfx);
            Choice(ref y, S, W, "SHOW FPS", ref set.showFps, new[] { "OFF", "ON" });
            GUI.EndScrollView();
            if (Btn(new Rect((W - 400 * S) * 0.5f, H - 130 * S, 400 * S, 86 * S), "BACK")) { ApplyPreset(); set.Save(); set.Apply(); ApplyGraphics(); screen = settingsBack; }
        }

        void ApplyPreset()
        {
            if (set.preset == 0) { set.shadows = 0; set.grassQ = 0; }
        }

        void ApplyGraphics()
        {
            if (world == null) return;
            float[] dens = { 0f, 0.3f, 0.6f, 0.85f, 1f };
            foreach (var t in world.tiles)
            {
                t.detailObjectDensity = dens[Mathf.Clamp(set.grassQ, 0, 4)];
                t.drawTreesAndFoliage = true;
                t.treeDistance = Mathf.Min(ZSettings.ViewDist[set.view], 1500f);
                t.heightmapPixelError = set.preset <= 1 ? 8 : set.preset == 2 ? 5 : 3;
            }
            cam.farClipPlane = ZSettings.ViewDist[set.view] * 1.4f + 600f;
        }

        void LoadingGUI(float S, float W, float H)
        {
            Box(new Rect(0, 0, W, H), Color.black);
            if (loadingTex != null) GUI.DrawTexture(new Rect(0, 0, W, H), loadingTex, ScaleMode.ScaleAndCrop);
            float p = world != null ? world.progress : 0f;
            Box(new Rect(W * 0.2f, H - 110 * S, W * 0.6f, 10 * S), new Color(1, 1, 1, 0.2f));
            Box(new Rect(W * 0.2f, H - 110 * S, W * 0.6f * p, 10 * S), Color.white);
            GUI.Label(new Rect(W * 0.2f, H - 170 * S, W * 0.6f, 50 * S), $"BUILDING THE CHUKOTKA COAST  {p * 100f:0}%", label);
        }

        void Bar(Rect r, float v, Color c) { Box(r, new Color(0, 0, 0, 0.45f)); Box(new Rect(r.x, r.y, r.width * Mathf.Clamp01(v), r.height), c); }

        void HudGUI(float S, float W, float H)
        {
            if (player == null) return;
            // compass strip (0.12.6): bearings every 15 deg, ticks every 5, red centre mark
            {
                float cw = W * 0.42f, cx = W * 0.5f, cy = 34 * S;
                float yawDeg = Mathf.Repeat(player.camYaw * Mathf.Rad2Deg, 360f);
                var cs = new GUIStyle(label) { alignment = TextAnchor.MiddleCenter, fontSize = Mathf.RoundToInt(22 * S) };
                for (int d = -90; d <= 90; d += 5)
                {
                    float b = Mathf.Repeat(Mathf.Round(yawDeg / 5f) * 5f + d, 360f);
                    float off = Mathf.DeltaAngle(yawDeg, b);
                    float x = cx + off / 90f * cw * 0.5f;
                    float a = 0.85f * (1f - Mathf.Abs(off) / 90f);
                    if (a <= 0) continue;
                    var o = GUI.color; GUI.color = new Color(1, 1, 1, a);
                    int bi = Mathf.RoundToInt(b) % 360;
                    if (bi % 15 == 0)
                    {
                        string[] names = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
                        string txt = bi % 45 == 0 ? names[bi / 45] : bi.ToString();
                        GUI.Label(new Rect(x - 40 * S, cy - 4 * S, 80 * S, 30 * S), txt, cs);
                        GUI.DrawTexture(new Rect(x - 1 * S, cy - 18 * S, 2 * S, 12 * S), white);
                    }
                    else GUI.DrawTexture(new Rect(x - 0.5f * S, cy - 14 * S, 1.5f * S, 7 * S), white);
                    GUI.color = o;
                }
                Box(new Rect(cx - 1.5f * S, cy - 22 * S, 3 * S, 18 * S), new Color(0.9f, 0.15f, 0.1f));
            }
            // survival stats (temperature, energy, food, blood, hydration, health)
            {
                float x = 30 * S, y = H - 300 * S, bw = 220 * S, bh = 12 * S;
                string[] n = { "TEMP", "ENERGY", "FOOD", "BLOOD", "WATER", "HEALTH" };
                float[] v = { Mathf.Clamp01((stats.temp - 34f) / 5f), stats.energy, stats.food, stats.blood, stats.hydration, stats.health };
                var ss = new GUIStyle(label) { fontSize = Mathf.RoundToInt(18 * S) };
                for (int i = 0; i < 6; ++i)
                {
                    GUI.Label(new Rect(x, y + i * 34 * S - 6 * S, 120 * S, 24 * S), n[i], ss);
                    Bar(new Rect(x + 100 * S, y + i * 34 * S, bw, bh), v[i], v[i] < 0.25f ? new Color(0.9f, 0.3f, 0.2f) : new Color(1, 1, 1, 0.85f));
                }
                GUI.Label(new Rect(x, y - 44 * S, 400 * S, 30 * S), $"STAMINA", ss);
                Bar(new Rect(x + 100 * S, y - 38 * S, bw, bh), player.stamina, player.exhausted ? new Color(0.9f, 0.6f, 0.2f) : new Color(0.6f, 0.85f, 1f));
            }
            // clock + season
            {
                int hh = Mathf.FloorToInt(env.tod), mm = Mathf.FloorToInt((env.tod - hh) * 60f);
                int dayN = (int)(env.hours / 24.0) + 1;
                GUI.Label(new Rect(W - 380 * S, 70 * S, 350 * S, 40 * S), $"DAY {dayN}  {ZEnvironment.SeasonNames[env.SeasonNow()]}  {hh:00}:{mm:00}", new GUIStyle(label) { alignment = TextAnchor.MiddleRight, fontSize = Mathf.RoundToInt(24 * S) });
            }
            // hotbar
            {
                float sz = 92 * S, gap = 10 * S, x0 = (W - (sz * ZItems.Hotbar + gap * (ZItems.Hotbar - 1))) * 0.5f, y = H - sz - 24 * S;
                for (int i = 0; i < ZItems.Hotbar; ++i)
                {
                    var r = new Rect(x0 + i * (sz + gap), y, sz, sz);
                    Box(r, player.heldItem == i ? new Color(1, 1, 1, 0.35f) : new Color(0, 0, 0, 0.4f));
                    DrawItem(r, hotbar[i], S);
                    buttonRects.Add(r);
                    if (GUI.Button(r, GUIContent.none, GUIStyle.none)) SelectHotbar(i);
                }
            }
            // action buttons (touch)
            {
                float b = 120 * S, x = W - b - 40 * S, y = H - b * 2.6f;
                if (Btn(new Rect(x, y, b, b * 0.7f), player.runHeld ? "WALK" : "RUN")) player.runHeld = !player.runHeld;
                if (Btn(new Rect(x - b - 20 * S, y, b, b * 0.7f), player.fpp ? "3RD" : "1ST")) player.fpp = !player.fpp;
                if (player.swim && Btn(new Rect(x, y - b * 0.9f, b, b * 0.7f), player.dive ? "SURFACE" : "DIVE")) player.dive = !player.dive;
                if (nearDrop >= 0 && Btn(new Rect(W * 0.5f - 200 * S, H * 0.62f, 400 * S, 80 * S), "TAKE " + ZItems.Info[drops[nearDrop].id].name)) PickUp();
                if (Btn(new Rect(W - 260 * S, 120 * S, 110 * S, 70 * S), "BAG")) screen = Screen.Inventory;
                if (Btn(new Rect(W - 140 * S, 120 * S, 110 * S, 70 * S), "II")) screen = Screen.Pause;
            }
            // joystick
            if (joyId >= 0)
            {
                float jr = (110f + 80f * set.joySize) * S;
                var bp = new Vector2(joyBase.x, H - joyBase.y); var kp = new Vector2(joyPos.x, H - joyPos.y);
                Box(new Rect(bp.x - jr, bp.y - 2 * S, jr * 2, 4 * S), new Color(1, 1, 1, 0.15f));
                Box(new Rect(bp.x - 2 * S, bp.y - jr, 4 * S, jr * 2), new Color(1, 1, 1, 0.15f));
                Box(new Rect(kp.x - 40 * S, kp.y - 40 * S, 80 * S, 80 * S), new Color(1, 1, 1, 0.35f));
            }
            if (player.dead)
            {
                Box(new Rect(0, 0, W, H), new Color(0.2f, 0, 0, 0.5f));
                GUI.Label(new Rect(0, H * 0.35f, W, 120 * S), "YOU DIED", title);
                if (Btn(new Rect((W - 420 * S) * 0.5f, H * 0.55f, 420 * S, 86 * S), "NEW LIFE")) { PlayerPrefs.DeleteKey(SaveKey); StartGame(false); }
            }
        }

        void DrawItem(Rect r, Slot s, float S)
        {
            if (s.id <= 0) return;
            var info = ZItems.Info[s.id];
            if (icons != null && info.icon >= 0)
            {
                const int cols = 10, rows = 10;
                int cx = info.icon % cols, cy = info.icon / cols;
                GUI.DrawTextureWithTexCoords(new Rect(r.x + 8 * S, r.y + 8 * S, r.width - 16 * S, r.height - 16 * S), icons,
                    new Rect(cx / (float)cols, 1f - (cy + 1) / (float)rows, 1f / cols, 1f / rows));
            }
            else GUI.Label(r, info.name.Substring(0, 2), new GUIStyle(label) { alignment = TextAnchor.MiddleCenter });
            if (s.n > 1) GUI.Label(new Rect(r.x, r.yMax - 30 * S, r.width - 8 * S, 28 * S), s.n.ToString(), new GUIStyle(label) { alignment = TextAnchor.MiddleRight, fontSize = Mathf.RoundToInt(20 * S) });
        }

        int invSel = -1;
        void InventoryGUI(float S, float W, float H)
        {
            Box(new Rect(0, 0, W, H), new Color(0, 0, 0, 0.82f));
            GUI.Label(new Rect(0, 30 * S, W, 80 * S), "INVENTORY", new GUIStyle(title) { fontSize = Mathf.RoundToInt(52 * S) });
            float sz = 96 * S, gap = 10 * S, x0 = (W - (sz * ZItems.BagCols + gap * (ZItems.BagCols - 1))) * 0.5f, y0 = 140 * S;
            for (int i = 0; i < ZItems.Bag + ZItems.Hotbar; ++i)
            {
                bool hb = i >= ZItems.Bag; int k = hb ? i - ZItems.Bag : i;
                Rect r = hb ? new Rect((W - (sz * ZItems.Hotbar + gap * 6)) * 0.5f + k * (sz + gap), y0 + 4 * (sz + gap) + 40 * S, sz, sz)
                            : new Rect(x0 + (k % ZItems.BagCols) * (sz + gap), y0 + (k / ZItems.BagCols) * (sz + gap), sz, sz);
                Box(r, invSel == i ? new Color(1, 1, 1, 0.35f) : new Color(1, 1, 1, hb ? 0.14f : 0.08f));
                Slot s = hb ? hotbar[k] : bag[k];
                DrawItem(r, s, S);
                buttonRects.Add(r);
                if (GUI.Button(r, GUIContent.none, GUIStyle.none))
                {
                    if (invSel < 0) { if (s.id > 0) invSel = i; }
                    else if (invSel == i) invSel = -1;
                    else
                    {   // move / swap
                        ref Slot a = ref (invSel >= ZItems.Bag ? ref hotbar[invSel - ZItems.Bag] : ref bag[invSel]);
                        ref Slot b = ref (hb ? ref hotbar[k] : ref bag[k]);
                        (a, b) = (b, a); invSel = -1;
                    }
                }
            }
            if (invSel >= 0)
            {
                ref Slot s = ref (invSel >= ZItems.Bag ? ref hotbar[invSel - ZItems.Bag] : ref bag[invSel]);
                if (s.id > 0)
                {
                    var info = ZItems.Info[s.id];
                    GUI.Label(new Rect(x0, H - 250 * S, W * 0.6f, 50 * S), info.name, label);
                    GUI.Label(new Rect(x0, H - 205 * S, W * 0.6f, 50 * S), info.desc, new GUIStyle(label) { fontSize = Mathf.RoundToInt(22 * S) });
                    string verb = ZItems.UseVerb(s.id);
                    if (verb != null && Btn(new Rect(W - x0 - 260 * S, H - 250 * S, 260 * S, 80 * S), verb)) { UseSlot(ref s); invSel = -1; }
                }
                else invSel = -1;
            }
            if (Btn(new Rect((W - 400 * S) * 0.5f, H - 120 * S, 400 * S, 86 * S), "CLOSE")) { invSel = -1; screen = Screen.Game; }
        }

        void PauseGUI(float S, float W, float H)
        {
            Box(new Rect(0, 0, W, H), new Color(0, 0, 0, 0.62f));
            GUI.Label(new Rect(0, H * 0.14f, W, 120 * S), "PAUSED", title);
            var st = new GUIStyle(label) { alignment = TextAnchor.MiddleCenter };
            GUI.Label(new Rect(0, H * 0.27f, W, 50 * S), $"DAY {(int)(env.hours / 24.0) + 1}  -  {ZEnvironment.SeasonNames[env.SeasonNow()]}", st);
            float bw = 480 * S, bh = 86 * S, x = (W - bw) * 0.5f, y = H * 0.38f;
            if (Btn(new Rect(x, y, bw, bh), "RESUME")) screen = Screen.Game; y += bh + 18 * S;
            if (Btn(new Rect(x, y, bw, bh), "SETTINGS")) { settingsBack = Screen.Pause; screen = Screen.Settings; } y += bh + 18 * S;
            if (Btn(new Rect(x, y, bw, bh), "SAVE AND QUIT")) { Save(); screen = Screen.Menu; cam.clearFlags = CameraClearFlags.SolidColor; cam.backgroundColor = Color.black; Time.timeScale = 1f; }
        }
    }
}
