# Zumiez for Unity (7000.0.0a7)

A port of the Zumiez engine (Game/src, C++ / OpenGL ES 3) to Unity **7000.0.0a7 (581996e1a8f7)** with URP 17.7.

Open in Unity Hub: `unityhub://7000.0.0a7/581996e1a8f7`, then *Add project from disk* and pick this `UnityProject` folder.

## First open

1. Let Unity import the packages (URP 17.7.0, uGUI 7.0.0, glTFast 6.22.0 for the `.glb` characters).
2. Run **Zumiez > Setup Project**. It creates the URP asset, the materials in `Assets/Zumiez/Resources/Materials` (ZLit, ZTransparent, ZWater, ZTerrain, ZSky), the scene `Assets/Zumiez/Scenes/Main.unity` and the player settings (landscape, IL2CPP, armeabi-v7a + arm64-v8a, Vulkan + GLES3).
3. Press Play. The game also boots from any empty scene (`ZGame` uses `RuntimeInitializeOnLoadMethod`).

## Builds

Menu **Zumiez > Build Android APK / Build Linux / Build Windows**, or from the command line:

```
Unity -batchmode -quit -projectPath UnityProject -executeMethod Zumiez.EditorTools.ZumiezBuild.BuildAndroid
Unity -batchmode -quit -projectPath UnityProject -executeMethod Zumiez.EditorTools.ZumiezBuild.BuildLinux
```

Output goes to `UnityProject/Builds/`. The Android build needs the Android Build Support module installed for 7000.0.0a7 and an activated Unity license.

## What is ported

| Engine part (C++) | Unity script |
|---|---|
| terrain.h (map, rivers, heightAt, ground types, normals) | `ZTerrain.cs`, `ZNoise.cs` (bit-exact: max height difference 0.0000 m over 195 test points) |
| world / scatter.inl (terrain tiles, splat layers, grass, trees, rocks, bushes, sea) | `ZWorld.cs`, `ZMeshes.cs` (Unity Terrain, 512 m tiles) |
| day/night, seasons, weather, rain | `ZEnvironment.cs` |
| player movement, stamina, swim/dive, slopes, ice axe, bump climbing, walk cycle, 3rd/1st person camera | `ZPlayer.cs` |
| ambience, footsteps per surface, birds | `ZAudio.cs` |
| settings, items, inventory slots, survival stats | `ZSettings.cs` |
| menu, character select, settings, loading, HUD (compass, stats, hotbar, joystick, buttons), pause, inventory, save | `ZGame.cs` (IMGUI) |

Not ported yet: volumetric clouds, sun rays/DOF/post effects (use URP Volume instead), mocap animations, corals, gulls flocking, the map screen.
