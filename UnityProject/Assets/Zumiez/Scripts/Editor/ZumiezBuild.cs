// Zumiez for Unity - editor setup and command line builds.
//   Menu: Zumiez > Setup Project      (URP asset, materials, main scene, player settings)
//   Menu: Zumiez > Build Android APK  (Builds/Android/Zumiez.apk, armeabi-v7a + arm64-v8a like the native build)
//   Menu: Zumiez > Build Linux        (Builds/Linux/Zumiez.x86_64)
// Batch mode:
//   Unity -batchmode -quit -projectPath UnityProject -executeMethod Zumiez.EditorTools.ZumiezBuild.Setup
//   Unity -batchmode -quit -projectPath UnityProject -executeMethod Zumiez.EditorTools.ZumiezBuild.BuildAndroid
//   Unity -batchmode -quit -projectPath UnityProject -executeMethod Zumiez.EditorTools.ZumiezBuild.BuildLinux
using System.IO;
using UnityEditor;
using UnityEditor.Build.Reporting;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.Rendering.Universal;

namespace Zumiez.EditorTools
{
    public static class ZumiezBuild
    {
        const string Root = "Assets/Zumiez";
        const string Mats = Root + "/Resources/Materials";
        const string Scene = Root + "/Scenes/Main.unity";

        [MenuItem("Zumiez/Setup Project")]
        public static void Setup()
        {
            Directory.CreateDirectory(Mats);
            Directory.CreateDirectory(Root + "/Settings");
            Directory.CreateDirectory(Root + "/Scenes");
            SetupPipeline();
            SetupMaterials();
            SetupScene();
            SetupPlayer();
            AssetDatabase.SaveAssets();
            AssetDatabase.Refresh();
            Debug.Log("Zumiez: project setup done");
        }

        static void SetupPipeline()
        {
            string rdPath = Root + "/Settings/ZumiezRenderer.asset", rpPath = Root + "/Settings/ZumiezURP.asset";
            var rp = AssetDatabase.LoadAssetAtPath<UniversalRenderPipelineAsset>(rpPath);
            if (rp == null)
            {
                var rd = ScriptableObject.CreateInstance<UniversalRendererData>();
                AssetDatabase.CreateAsset(rd, rdPath);
                rp = UniversalRenderPipelineAsset.Create(rd);
                AssetDatabase.CreateAsset(rp, rpPath);
            }
            rp.shadowDistance = 90f;
            rp.shadowCascadeCount = 2;
            rp.supportsHDR = true;
            rp.msaaSampleCount = 2;
            rp.renderScale = 1f;
            EditorUtility.SetDirty(rp);
            GraphicsSettings.defaultRenderPipeline = rp;
            for (int i = 0; i < QualitySettings.names.Length; ++i)
            {
                QualitySettings.SetQualityLevel(i, false);
                QualitySettings.renderPipeline = rp;
            }
        }

        static Material SaveMat(string name, Shader sh, System.Action<Material> init)
        {
            string path = Mats + "/" + name + ".mat";
            var m = AssetDatabase.LoadAssetAtPath<Material>(path);
            if (m == null) { m = new Material(sh); AssetDatabase.CreateAsset(m, path); }
            else m.shader = sh;
            init?.Invoke(m);
            EditorUtility.SetDirty(m);
            return m;
        }

        static void MakeTransparent(Material m)
        {
            m.SetFloat("_Surface", 1f); m.SetFloat("_Blend", 0f);
            m.SetFloat("_SrcBlend", (float)BlendMode.SrcAlpha); m.SetFloat("_DstBlend", (float)BlendMode.OneMinusSrcAlpha);
            m.SetFloat("_ZWrite", 0f);
            m.EnableKeyword("_SURFACE_TYPE_TRANSPARENT");
            m.SetOverrideTag("RenderType", "Transparent");
            m.renderQueue = (int)RenderQueue.Transparent;
        }

        static void SetupMaterials()
        {
            Shader lit = Shader.Find("Universal Render Pipeline/Lit") ?? Shader.Find("Standard");
            Shader terrain = Shader.Find("Universal Render Pipeline/Terrain/Lit") ?? Shader.Find("Nature/Terrain/Standard");
            Shader sky = Shader.Find("Skybox/Procedural");
            SaveMat("ZLit", lit, m => { m.SetFloat("_Smoothness", 0.15f); m.enableInstancing = true; });
            SaveMat("ZTransparent", lit, m => { MakeTransparent(m); m.SetFloat("_Smoothness", 0.5f); });
            SaveMat("ZWater", lit, m =>
            {
                MakeTransparent(m);
                m.SetColor("_BaseColor", new Color(0.06f, 0.20f, 0.26f, 0.66f));
                m.SetFloat("_Smoothness", 0.93f); m.SetFloat("_Metallic", 0.0f);
                m.SetFloat("_ReceiveShadows", 1f);
            });
            if (terrain != null) SaveMat("ZTerrain", terrain, null);
            if (sky != null) SaveMat("ZSky", sky, m =>
            {
                m.SetFloat("_SunDisk", 2f); m.SetFloat("_SunSize", 0.035f); m.SetFloat("_SunSizeConvergence", 6f);
                m.SetFloat("_AtmosphereThickness", 1.0f); m.SetFloat("_Exposure", 1.2f);
            });
        }

        static void SetupScene()
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var cg = new GameObject("Main Camera") { tag = "MainCamera" };
            var cam = cg.AddComponent<Camera>();
            cam.clearFlags = CameraClearFlags.SolidColor; cam.backgroundColor = Color.black;
            cam.nearClipPlane = 0.08f; cam.farClipPlane = 6000f;
            cg.AddComponent<AudioListener>();
            new GameObject("Zumiez").AddComponent<ZGame>();
            EditorSceneManager.SaveScene(scene, Scene);
            EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(Scene, true) };
        }

        static void SetupPlayer()
        {
            PlayerSettings.companyName = "JebetrexxMC";
            PlayerSettings.productName = "Zumiez";
            PlayerSettings.bundleVersion = "0.13.0";
            PlayerSettings.SetApplicationIdentifier(UnityEditor.Build.NamedBuildTarget.Android, "com.jebetrexxmc.zumiez");
            PlayerSettings.SetApplicationIdentifier(UnityEditor.Build.NamedBuildTarget.Standalone, "com.jebetrexxmc.zumiez");
            PlayerSettings.Android.bundleVersionCode = 23;
            PlayerSettings.Android.minSdkVersion = AndroidSdkVersions.AndroidApiLevel24;
            PlayerSettings.Android.targetArchitectures = AndroidArchitecture.ARMv7 | AndroidArchitecture.ARM64;
            PlayerSettings.SetScriptingBackend(UnityEditor.Build.NamedBuildTarget.Android, ScriptingImplementation.IL2CPP);
            PlayerSettings.defaultInterfaceOrientation = UIOrientation.AutoRotation;
            PlayerSettings.allowedAutorotateToPortrait = false; PlayerSettings.allowedAutorotateToPortraitUpsideDown = false;
            PlayerSettings.allowedAutorotateToLandscapeLeft = true; PlayerSettings.allowedAutorotateToLandscapeRight = true;
            PlayerSettings.colorSpace = ColorSpace.Linear;
            PlayerSettings.SetUseDefaultGraphicsAPIs(BuildTarget.Android, false);
            PlayerSettings.SetGraphicsAPIs(BuildTarget.Android, new[] { GraphicsDeviceType.Vulkan, GraphicsDeviceType.OpenGLES3 });
        }

        static void Build(BuildTarget target, string path)
        {
            Setup();
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            var opts = new BuildPlayerOptions { scenes = new[] { Scene }, locationPathName = path, target = target, options = BuildOptions.None };
            BuildReport r = BuildPipeline.BuildPlayer(opts);
            Debug.Log($"Zumiez: build {target} -> {path}: {r.summary.result}, {r.summary.totalSize / (1024 * 1024)} MB, {r.summary.totalErrors} errors");
            if (Application.isBatchMode) EditorApplication.Exit(r.summary.result == BuildResult.Succeeded ? 0 : 1);
        }

        [MenuItem("Zumiez/Build Android APK")]
        public static void BuildAndroid() => Build(BuildTarget.Android, "Builds/Android/Zumiez.apk");

        [MenuItem("Zumiez/Build Linux")]
        public static void BuildLinux() => Build(BuildTarget.StandaloneLinux64, "Builds/Linux/Zumiez.x86_64");

        [MenuItem("Zumiez/Build Windows")]
        public static void BuildWindows() => Build(BuildTarget.StandaloneWindows64, "Builds/Windows/Zumiez.exe");
    }
}
