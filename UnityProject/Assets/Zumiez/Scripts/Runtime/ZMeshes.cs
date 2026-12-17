// Zumiez for Unity - procedural meshes (like props.h / scatter.inl in the native engine): trees, rocks, bushes,
// the sea plane and a fallback survivor body when a character model is missing.
using System.Collections.Generic;
using UnityEngine;

namespace Zumiez
{
    public static class ZMeshes
    {
        static Transform templateRoot;
        static Material bark;

        /// <summary>An inactive GameObject used as a terrain tree prototype "prefab".</summary>
        public static GameObject Template(string name, Mesh mesh, Material main)
        {
            if (templateRoot == null)
            {
                var r = new GameObject("ZumiezTemplates"); r.SetActive(false); Object.DontDestroyOnLoad(r); templateRoot = r.transform;
            }
            if (bark == null) bark = ZWorld.MakeMaterial(new Color(0.30f, 0.24f, 0.19f), false, Resources.Load<Texture2D>("Terrain/bark"));
            var go = new GameObject(name);
            go.transform.SetParent(templateRoot, false);
            go.AddComponent<MeshFilter>().sharedMesh = mesh;
            var mr = go.AddComponent<MeshRenderer>();
            mr.sharedMaterials = mesh.subMeshCount > 1 ? new[] { bark, main } : new[] { main };
            return go;
        }

        class Builder
        {
            public readonly List<Vector3> v = new List<Vector3>();
            public readonly List<Vector2> uv = new List<Vector2>();
            public readonly List<int>[] tri = { new List<int>(), new List<int>() };

            public void Cone(Vector3 basePos, float r0, float r1, float h, int seg, int sub, float jitter = 0f, int seed = 0)
            {
                int b = v.Count;
                for (int k = 0; k <= seg; ++k)
                {
                    float a = k * Mathf.PI * 2f / seg;
                    float j = jitter * (ZNoise.Hash2(k % seg, seed) - 0.5f);
                    var d = new Vector3(Mathf.Cos(a), 0, Mathf.Sin(a));
                    v.Add(basePos + d * (r0 * (1f + j))); uv.Add(new Vector2(k / (float)seg, 0));
                    v.Add(basePos + d * (r1 * (1f + j)) + Vector3.up * h); uv.Add(new Vector2(k / (float)seg, 1));
                }
                for (int k = 0; k < seg; ++k)
                {
                    int a0 = b + k * 2, a1 = a0 + 1, b0 = a0 + 2, b1 = a0 + 3;
                    tri[sub].AddRange(new[] { a0, a1, b0, b0, a1, b1 });
                }
                if (r0 > 0.001f)
                {   // underside cap
                    int c = v.Count; v.Add(basePos); uv.Add(new Vector2(0.5f, 0.5f));
                    for (int k = 0; k < seg; ++k) tri[sub].AddRange(new[] { c, b + (k + 1) * 2, b + k * 2 });
                }
            }

            public void Blob(Vector3 c, Vector3 r, int sub, int seed, float rough)
            {
                const int la = 7, lo = 10;
                int b = v.Count;
                for (int i = 0; i <= la; ++i)
                    for (int k = 0; k <= lo; ++k)
                    {
                        float th = i * Mathf.PI / la, ph = k * Mathf.PI * 2f / lo;
                        var d = new Vector3(Mathf.Sin(th) * Mathf.Cos(ph), Mathf.Cos(th), Mathf.Sin(th) * Mathf.Sin(ph));
                        float n = 1f + rough * (ZNoise.Fbm(d.x * 2.1f + seed, d.y * 2.1f + d.z * 1.7f, 3));
                        v.Add(c + Vector3.Scale(d, r) * n); uv.Add(new Vector2(k / (float)lo, i / (float)la));
                    }
                for (int i = 0; i < la; ++i)
                    for (int k = 0; k < lo; ++k)
                    {
                        int a0 = b + i * (lo + 1) + k, a1 = a0 + 1, b0 = a0 + lo + 1, b1 = b0 + 1;
                        tri[sub].AddRange(new[] { a0, a1, b0, b0, a1, b1 });
                    }
            }

            public Mesh Build(string name, bool twoSub = true)
            {
                var m = new Mesh { name = name };
                m.SetVertices(v); m.SetUVs(0, uv);
                if (twoSub) { m.subMeshCount = 2; m.SetTriangles(tri[0], 0); m.SetTriangles(tri[1], 1); }
                else { var all = new List<int>(tri[0]); all.AddRange(tri[1]); m.SetTriangles(all, 0); }
                m.RecalculateNormals(); m.RecalculateBounds();
                return m;
            }
        }

        public static Mesh Spruce()
        {
            var b = new Builder();
            b.Cone(Vector3.zero, 0.22f, 0.06f, 9.5f, 8, 0);
            for (int k = 0; k < 6; ++k)
            {
                float y = 1.6f + k * 1.35f, r = 2.1f * (1f - k / 6.5f) + 0.35f;
                b.Cone(new Vector3(0, y, 0), r, 0.05f, 2.4f - k * 0.12f, 12, 1, 0.35f, k * 13);
            }
            return b.Build("Spruce");
        }

        public static Mesh Pine()
        {
            var b = new Builder();
            b.Cone(Vector3.zero, 0.24f, 0.08f, 11f, 8, 0);
            b.Blob(new Vector3(0, 9.2f, 0), new Vector3(2.2f, 1.6f, 2.2f), 1, 3, 0.35f);
            b.Blob(new Vector3(0.6f, 7.4f, -0.4f), new Vector3(1.6f, 1.1f, 1.6f), 1, 7, 0.35f);
            return b.Build("Pine");
        }

        public static Mesh Broadleaf()
        {
            var b = new Builder();
            b.Cone(Vector3.zero, 0.2f, 0.09f, 6.5f, 8, 0);
            b.Blob(new Vector3(0, 6.2f, 0), new Vector3(2.6f, 2.4f, 2.6f), 1, 5, 0.4f);
            b.Blob(new Vector3(1.1f, 5.0f, 0.5f), new Vector3(1.7f, 1.5f, 1.7f), 1, 9, 0.4f);
            b.Blob(new Vector3(-1.0f, 4.8f, -0.6f), new Vector3(1.6f, 1.4f, 1.6f), 1, 11, 0.4f);
            return b.Build("Broadleaf");
        }

        public static Mesh Bush()
        {
            var b = new Builder();
            b.Blob(new Vector3(0, 0.45f, 0), new Vector3(0.9f, 0.6f, 0.9f), 1, 2, 0.45f);
            b.Blob(new Vector3(0.5f, 0.35f, 0.3f), new Vector3(0.6f, 0.45f, 0.6f), 1, 4, 0.45f);
            return b.Build("Bush", false);
        }

        public static Mesh Rock(int seed)
        {
            var b = new Builder();
            b.Blob(new Vector3(0, 0.25f, 0), new Vector3(0.75f, 0.55f, 0.6f), 1, seed, 0.6f);
            return b.Build("Rock", false);
        }

        public static Mesh Plane(float size, int n)
        {
            var m = new Mesh { name = "SeaPlane", indexFormat = UnityEngine.Rendering.IndexFormat.UInt32 };
            var v = new Vector3[(n + 1) * (n + 1)]; var uv = new Vector2[v.Length]; var t = new int[n * n * 6];
            for (int j = 0; j <= n; ++j)
                for (int i = 0; i <= n; ++i)
                {
                    // denser near the centre (the player), coarse toward the horizon
                    float u = i / (float)n * 2f - 1f, w = j / (float)n * 2f - 1f;
                    u = Mathf.Sign(u) * u * u; w = Mathf.Sign(w) * w * w;
                    v[j * (n + 1) + i] = new Vector3(u * size * 0.5f, 0, w * size * 0.5f);
                    uv[j * (n + 1) + i] = new Vector2(u * size * 0.02f, w * size * 0.02f);
                }
            int k = 0;
            for (int j = 0; j < n; ++j)
                for (int i = 0; i < n; ++i)
                {
                    int a = j * (n + 1) + i, b2 = a + 1, c = a + n + 1, d = c + 1;
                    t[k++] = a; t[k++] = c; t[k++] = b2; t[k++] = b2; t[k++] = c; t[k++] = d;
                }
            m.vertices = v; m.uv = uv; m.triangles = t; m.RecalculateNormals(); m.RecalculateBounds();
            m.bounds = new Bounds(Vector3.zero, new Vector3(size, 10, size));
            return m;
        }

        /// <summary>Simple survivor body (used only when the GLB character could not be loaded).</summary>
        public static GameObject FallbackBody(Color shirt)
        {
            var root = new GameObject("Survivor");
            void Part(PrimitiveType t, Vector3 p, Vector3 s, Color c)
            {
                var g = GameObject.CreatePrimitive(t);
                Object.Destroy(g.GetComponent<Collider>());
                g.transform.SetParent(root.transform, false); g.transform.localPosition = p; g.transform.localScale = s;
                g.GetComponent<Renderer>().sharedMaterial = ZWorld.MakeMaterial(c);
            }
            Part(PrimitiveType.Capsule, new Vector3(0, 1.25f, 0), new Vector3(0.42f, 0.38f, 0.26f), shirt);
            Part(PrimitiveType.Sphere, new Vector3(0, 1.66f, 0), new Vector3(0.22f, 0.25f, 0.23f), new Color(0.85f, 0.68f, 0.56f));
            Part(PrimitiveType.Capsule, new Vector3(-0.11f, 0.45f, 0), new Vector3(0.16f, 0.45f, 0.16f), new Color(0.2f, 0.25f, 0.35f));
            Part(PrimitiveType.Capsule, new Vector3(0.11f, 0.45f, 0), new Vector3(0.16f, 0.45f, 0.16f), new Color(0.2f, 0.25f, 0.35f));
            return root;
        }
    }
}
