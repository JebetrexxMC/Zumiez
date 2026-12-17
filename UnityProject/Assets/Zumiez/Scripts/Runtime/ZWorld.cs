// Zumiez for Unity - builds the world from the ported height field: Unity Terrain tiles (2 m grid, same as the native
// full-detail chunks), ground textures by height / slope / beach / river, photo grass details, taiga trees and rocks
// (ScatterAt is a simplified ForestAt from scatter.inl), and the open sea at y = 0.
using System.Collections;
using System.Collections.Generic;
using System.Threading.Tasks;
using UnityEngine;
using static Zumiez.ZNoise;

namespace Zumiez
{
    public class ZWorld : MonoBehaviour
    {
        public const int TileRes = 257;                  // heightmap samples per tile side
        public const float TileSize = (TileRes - 1) * ZTerrain.Spacing;   // 512 m
        public const float MinY = -32f, SizeY = 140f;
        public float progress;
        public bool ready;
        public readonly List<Terrain> tiles = new List<Terrain>();

        // trunk / boulder collision cells (8 m)
        readonly Dictionary<long, List<Vector4>> blockers = new Dictionary<long, List<Vector4>>();

        static Material litTemplate, transparentTemplate;

        public static Material MakeMaterial(Color c, bool transparent = false, Texture tex = null)
        {
            if (litTemplate == null) litTemplate = Resources.Load<Material>("Materials/ZLit");
            if (transparentTemplate == null) transparentTemplate = Resources.Load<Material>("Materials/ZTransparent");
            Material src = transparent ? transparentTemplate : litTemplate;
            Material m = src != null ? new Material(src) : new Material(Shader.Find("Universal Render Pipeline/Lit") ?? Shader.Find("Standard"));
            if (m.HasProperty("_BaseColor")) m.SetColor("_BaseColor", c);
            if (m.HasProperty("_Color")) m.SetColor("_Color", c);
            if (tex != null) { if (m.HasProperty("_BaseMap")) m.SetTexture("_BaseMap", tex); if (m.HasProperty("_MainTex")) m.SetTexture("_MainTex", tex); }
            return m;
        }

        public IEnumerator Build()
        {
            progress = 0; ready = false;
            var hm = Resources.Load<TextAsset>("Map/terrain");
            var rv = Resources.Load<TextAsset>("Map/rivers");
            yield return null;
            var load = Task.Run(() => { ZTerrain.LoadMap(hm != null ? hm.bytes : null); ZTerrain.SetRiverMouths(rv != null ? rv.text : ""); });
            while (!load.IsCompleted) { progress = 0.05f; yield return null; }
            Rect wr = ZTerrain.WorldRect();
            int nx = Mathf.CeilToInt(wr.width / TileSize), nz = Mathf.CeilToInt(wr.height / TileSize);
            float ox = Mathf.Floor(wr.xMin / ZTerrain.Spacing) * ZTerrain.Spacing, oz = Mathf.Floor(wr.yMin / ZTerrain.Spacing) * ZTerrain.Spacing;

            TerrainLayer[] layers = BuildLayers();
            DetailPrototype[] grass = BuildGrass();
            TreePrototype[] trees = BuildTreePrototypes();
            Material terrainMat = Resources.Load<Material>("Materials/ZTerrain");

            var grid = new Terrain[nx, nz];
            int total = nx * nz, done = 0;
            for (int tz = 0; tz < nz; ++tz)
                for (int tx = 0; tx < nx; ++tx)
                {
                    float px = ox + tx * TileSize, pz = oz + tz * TileSize;
                    float[,] heights = new float[TileRes, TileRes];
                    var job = Task.Run(() => Parallel.For(0, TileRes, j =>
                    {
                        for (int i = 0; i < TileRes; ++i)
                            heights[j, i] = Mathf.Clamp01((ZTerrain.HeightAt(px + i * ZTerrain.Spacing, pz + j * ZTerrain.Spacing) - MinY) / SizeY);
                    }));
                    while (!job.IsCompleted) yield return null;
                    bool anyLand = false;
                    float seaN = (0f - MinY) / SizeY;
                    foreach (float v in heights) if (v > seaN - 0.01f) { anyLand = true; break; }

                    var td = new TerrainData { heightmapResolution = TileRes };
                    td.size = new Vector3(TileSize, SizeY, TileSize);
                    td.SetHeights(0, 0, heights);
                    td.terrainLayers = layers;
                    td.alphamapResolution = 256;
                    td.SetAlphamaps(0, 0, Splat(px, pz, 256, layers.Length));
                    if (anyLand)
                    {
                        td.SetDetailResolution(256, 16);
                        td.detailPrototypes = grass;
                        for (int k = 0; k < grass.Length; ++k) td.SetDetailLayer(0, 0, k, GrassLayer(px, pz, 256, k));
                        td.treePrototypes = trees;
                        td.SetTreeInstances(Scatter(px, pz).ToArray(), false);
                    }
                    td.wavingGrassAmount = 0.25f; td.wavingGrassSpeed = 0.4f; td.wavingGrassStrength = 0.3f;
                    var go = Terrain.CreateTerrainGameObject(td);
                    go.name = $"Terrain_{tx}_{tz}";
                    go.transform.SetParent(transform);
                    go.transform.position = new Vector3(px, MinY, pz);
                    var t = go.GetComponent<Terrain>();
                    if (terrainMat != null) t.materialTemplate = terrainMat;
                    t.heightmapPixelError = 4; t.basemapDistance = 220;
                    t.detailObjectDistance = 60; t.detailObjectDensity = 0.8f;
                    t.treeDistance = 900; t.treeBillboardDistance = 160;
                    t.drawInstanced = true;
                    grid[tx, tz] = t; tiles.Add(t);
                    progress = 0.08f + 0.88f * (++done) / total;
                    yield return null;
                }
            for (int tz = 0; tz < nz; ++tz)
                for (int tx = 0; tx < nx; ++tx)
                    grid[tx, tz].SetNeighbors(tx > 0 ? grid[tx - 1, tz] : null, tz < nz - 1 ? grid[tx, tz + 1] : null,
                                              tx < nx - 1 ? grid[tx + 1, tz] : null, tz > 0 ? grid[tx, tz - 1] : null);
            BuildSea();
            progress = 1f; ready = true;
        }

        // ------------------------------------------------------------------ ground textures
        static TerrainLayer Layer(string tex, float tile, Color tint)
        {
            var l = new TerrainLayer { diffuseTexture = Resources.Load<Texture2D>("Terrain/" + tex), tileSize = new Vector2(tile, tile) };
            l.diffuseRemapMax = new Vector4(tint.r, tint.g, tint.b, 1f);
            l.smoothness = 0.05f;
            return l;
        }
        static TerrainLayer[] BuildLayers() => new[]
        {
            Layer("grass", 6f, Color.white),                           // 0 grass
            Layer("meadow", 8f, Color.white),                          // 1 meadow
            Layer("dirt", 5f, Color.white),                            // 2 dirt / river banks
            Layer("rock", 10f, Color.white),                           // 3 rock
            Layer("dirt", 4f, new Color(1.35f, 1.22f, 0.95f)),          // 4 beach sand
            Layer("rock", 14f, new Color(1.6f, 1.65f, 1.75f)),          // 5 snow / alpine
        };

        static float[,,] Splat(float px, float pz, int res, int n)
        {
            var a = new float[res, res, n];
            float step = TileSize / (res - 1);
            Parallel.For(0, res, j =>
            {
                for (int i = 0; i < res; ++i)
                {
                    float x = px + i * step, z = pz + j * step;
                    float hh = ZTerrain.HeightAt(x, z);
                    float hx = ZTerrain.HeightAt(x + 1.5f, z) - ZTerrain.HeightAt(x - 1.5f, z), hz = ZTerrain.HeightAt(x, z + 1.5f) - ZTerrain.HeightAt(x, z - 1.5f);
                    float slope = Mathf.Sqrt(hx * hx + hz * hz) / 3f;
                    float rock = Smooth01((slope - 0.55f) / 0.35f);
                    float sand = 1f - Smooth01((hh - 0.9f) / 1.4f);
                    float snow = Smooth01((hh - 55f) / 12f) * (1f - rock * 0.6f);
                    float river = 1f - Smooth01((ZTerrain.RiverDist(x, z) - 0.5f) / 3f);
                    float meadow = Smooth01((Fbm(x * 0.012f + 3f, z * 0.012f - 1f, 3) + 0.05f) / 0.3f);
                    float dirt = Mathf.Max(river, Smooth01((Fbm(x * 0.05f, z * 0.05f, 2) - 0.25f) / 0.2f) * 0.6f);
                    float w0 = 1f, w1 = meadow, w2 = dirt, w3 = rock * 3f, w4 = sand * 3f, w5 = snow * 3f;
                    float rest = Mathf.Clamp01(1f - Mathf.Max(rock, Mathf.Max(sand, snow)));
                    w0 *= rest * (1f - meadow * 0.7f); w1 *= rest; w2 *= rest;
                    float s = w0 + w1 + w2 + w3 + w4 + w5 + 1e-5f;
                    a[j, i, 0] = w0 / s; a[j, i, 1] = w1 / s; a[j, i, 2] = w2 / s; a[j, i, 3] = w3 / s; a[j, i, 4] = w4 / s; a[j, i, 5] = w5 / s;
                }
            });
            return a;
        }

        // ------------------------------------------------------------------ grass (photo clumps from assets/grass/clumps.png)
        static DetailPrototype[] BuildGrass()
        {
            var list = new List<DetailPrototype>();
            for (int k = 0; k < 6; ++k)
            {
                var tex = Resources.Load<Texture2D>("Terrain/grass_" + k);
                if (tex == null) continue;
                bool tall = k >= 4;
                list.Add(new DetailPrototype
                {
                    prototypeTexture = tex, renderMode = DetailRenderMode.GrassBillboard, usePrototypeMesh = false, useInstancing = false,
                    minWidth = tall ? 0.45f : 0.6f, maxWidth = tall ? 0.8f : 1.1f, minHeight = tall ? 0.55f : 0.3f, maxHeight = tall ? 1.0f : 0.6f,
                    healthyColor = k == 3 ? new Color(0.85f, 0.75f, 0.5f) : new Color(0.75f, 0.85f, 0.6f), dryColor = new Color(0.8f, 0.72f, 0.45f),
                    noiseSpread = 0.3f,
                });
            }
            return list.ToArray();
        }

        static int[,] GrassLayer(float px, float pz, int res, int k)
        {
            var a = new int[res, res];
            float step = TileSize / res;
            Parallel.For(0, res, j =>
            {
                for (int i = 0; i < res; ++i)
                {
                    float x = px + (i + 0.5f) * step, z = pz + (j + 0.5f) * step;
                    float hh = ZTerrain.HeightAt(x, z);
                    if (hh < 1.6f || hh > 52f || ZTerrain.RiverDist(x, z) < 0.8f) continue;
                    float lush = Smooth01((Fbm(x * 0.006f + 1.3f, z * 0.006f - 2.1f, 3) + 0.15f) / 0.4f);
                    float patch = Smooth01((Fbm(x * 0.2f + k * 7f, z * 0.2f - k * 3f, 2) + 0.05f) / 0.25f);
                    float kindW = k < 3 ? 1f : k == 3 ? 0.35f : 0.5f * Smooth01((Fbm(x * 0.03f + 9f, z * 0.03f, 2) + 0.1f) / 0.3f);
                    float d = lush * patch * kindW * 5f;
                    float r = Hash2((int)(x * 3.1f) + k * 977, (int)(z * 2.7f));
                    a[j, i] = Mathf.FloorToInt(d + r);
                }
            });
            return a;
        }

        // ------------------------------------------------------------------ trees and rocks
        static TreePrototype[] BuildTreePrototypes()
        {
            return new[]
            {
                new TreePrototype { prefab = ZMeshes.Template("Spruce", ZMeshes.Spruce(), MakeMaterial(new Color(0.16f, 0.24f, 0.13f))) },
                new TreePrototype { prefab = ZMeshes.Template("Pine", ZMeshes.Pine(), MakeMaterial(new Color(0.20f, 0.29f, 0.15f))) },
                new TreePrototype { prefab = ZMeshes.Template("Birch", ZMeshes.Broadleaf(), MakeMaterial(new Color(0.33f, 0.43f, 0.18f))) },
                new TreePrototype { prefab = ZMeshes.Template("Rock", ZMeshes.Rock(7), MakeMaterial(new Color(0.42f, 0.41f, 0.39f), false, Resources.Load<Texture2D>("Terrain/rocks"))) },
                new TreePrototype { prefab = ZMeshes.Template("Bush", ZMeshes.Bush(), MakeMaterial(new Color(0.22f, 0.32f, 0.14f))) },
            };
        }

        /// <summary>Forest density, a simplified ForestAt() of scatter.inl (tree line ~41 m in the small world).</summary>
        static float ForestAt(float x, float z, float hh, float slope)
        {
            float groves = Smooth01((Fbm(x * 0.008f + 2f, z * 0.008f + 5f, 3) + 0.02f) / 0.25f);
            float rough = Smooth01(slope / 0.6f);
            float line = 1f - Smooth01((hh - (41f + 7f * Fbm(x * 0.01f, z * 0.01f, 2))) / 6f);
            return Mathf.Clamp01((0.25f + 0.5f * rough + 0.6f * groves) * line) * 0.52f;
        }

        List<TreeInstance> Scatter(float px, float pz)
        {
            var list = new List<TreeInstance>();
            const float cellM = 6f;
            int n = (int)(TileSize / cellM);
            for (int j = 0; j < n; ++j)
                for (int i = 0; i < n; ++i)
                {
                    int gi = Mathf.RoundToInt(px / cellM) + i, gj = Mathf.RoundToInt(pz / cellM) + j;
                    float r0 = Hash2(gi, gj), r1 = Hash2(gi + 7919, gj), r2 = Hash2(gi, gj + 104729), r3 = Hash2(gi * 3 + 1, gj * 5 + 2);
                    float x = px + (i + r1) * cellM, z = pz + (j + r2) * cellM;
                    float hh = ZTerrain.HeightAt(x, z);
                    if (hh < 2.2f) continue;
                    float rd = ZTerrain.RiverDist(x, z);
                    var nrm = ZTerrain.NormalAt(x, z);
                    float slope = Mathf.Sqrt(nrm.x * nrm.x + nrm.z * nrm.z) / Mathf.Max(0.05f, nrm.y);
                    int proto = -1; float scale = 1f;
                    float forest = rd < 7f ? 0f : ForestAt(x, z, hh, slope);
                    if (r0 < forest)
                    {
                        float kind = Fbm(x * 0.004f + 4f, z * 0.004f, 2);
                        proto = kind > 0.12f ? 2 : r3 < 0.6f ? 0 : 1;
                        scale = 0.75f + 0.5f * r3;
                    }
                    else if (r0 < forest + 0.05f + 0.25f * Smooth01((slope - 0.5f) / 0.5f) + (rd < 4f && rd > -0.5f ? 0.3f : 0f)) { proto = 3; scale = 0.4f + 1.4f * r3 * r3; }
                    else if (r0 > 0.985f && slope < 0.5f) { proto = 4; scale = 0.7f + 0.6f * r3; }
                    if (proto < 0) continue;
                    float tx = (x - px) / TileSize, tz = (z - pz) / TileSize;
                    float ny = (ZTerrain.GroundAt(x, z) - (proto == 3 ? 0.25f * scale : 0.05f) - MinY) / SizeY;
                    list.Add(new TreeInstance
                    {
                        position = new Vector3(tx, ny, tz), prototypeIndex = proto,
                        widthScale = scale, heightScale = scale * (proto == 3 ? 0.7f + 0.5f * r1 : 1f),
                        rotation = r1 * Mathf.PI * 2f, color = Color.white, lightmapColor = Color.white,
                    });
                    if (proto != 4)
                    {
                        float rad = proto == 3 ? 0.55f * scale : 0.22f * scale;
                        long key = Key(x, z);
                        lock (blockers) { if (!blockers.TryGetValue(key, out var l)) blockers[key] = l = new List<Vector4>(); l.Add(new Vector4(x, z, rad, 0)); }
                    }
                }
            return list;
        }

        static long Key(float x, float z) => ((long)Mathf.FloorToInt(x / 8f) << 32) ^ (uint)Mathf.FloorToInt(z / 8f);

        /// <summary>Pushes a circle (player) out of tree trunks and boulders (port of scatter::Collide).</summary>
        public Vector3 Collide(Vector3 p, float r)
        {
            for (int dj = -1; dj <= 1; ++dj)
                for (int di = -1; di <= 1; ++di)
                {
                    if (!blockers.TryGetValue(Key(p.x + di * 8f, p.z + dj * 8f), out var l)) continue;
                    foreach (var b in l)
                    {
                        float dx = p.x - b.x, dz = p.z - b.y, d = Mathf.Sqrt(dx * dx + dz * dz), m = r + b.z;
                        if (d < m && d > 1e-4f) { p.x = b.x + dx / d * m; p.z = b.y + dz / d * m; }
                    }
                }
            return p;
        }

        // ------------------------------------------------------------------ sea
        void BuildSea()
        {
            var go = new GameObject("Sea");
            go.transform.SetParent(transform);
            var mf = go.AddComponent<MeshFilter>(); mf.sharedMesh = ZMeshes.Plane(9000f, 48);
            var mr = go.AddComponent<MeshRenderer>();
            var water = Resources.Load<Material>("Materials/ZWater");
            mr.sharedMaterial = water != null ? water : MakeMaterial(new Color(0.07f, 0.22f, 0.28f, 0.72f), true);
            mr.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
            Rect wr = ZTerrain.WorldRect();
            go.transform.position = new Vector3(wr.center.x, 0f, wr.center.y);
            go.AddComponent<ZSea>();
        }
    }

    /// <summary>Slow swell on the sea surface (vertex waves, as in kWaterVS).</summary>
    public class ZSea : MonoBehaviour
    {
        Mesh mesh; Vector3[] baseV, v;
        void Start() { mesh = GetComponent<MeshFilter>().mesh; baseV = mesh.vertices; v = (Vector3[])baseV.Clone(); }
        void Update()
        {
            if (mesh == null) return;
            float t = Time.time;
            var cam = Camera.main;
            if (cam != null) { var p = transform.position; p.x = Mathf.Round(cam.transform.position.x / 200f) * 200f; p.z = Mathf.Round(cam.transform.position.z / 200f) * 200f; transform.position = p; }
            Vector3 o = transform.position;
            for (int i = 0; i < v.Length; ++i)
            {
                float x = baseV[i].x + o.x, z = baseV[i].z + o.z;
                v[i].y = 0.12f * Mathf.Sin(x * 0.11f + t * 0.9f) + 0.08f * Mathf.Sin(z * 0.17f - t * 1.3f);
            }
            mesh.vertices = v; mesh.RecalculateNormals();
        }
    }
}
