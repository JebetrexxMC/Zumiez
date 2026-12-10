# Zumiez

A native Android 3D game. It has realistic characters (more than 100,000 vertices each), a terrain-only open world, a menu screen on an empty black background, a touch joystick, drag-to-look and a free camera.

One APK, `Zumiez.apk`, contains both **armeabi-v7a** (older 32-bit phones) and **arm64-v8a** (newer 64-bit phones). Android picks the right library when it installs the app. Requirements: Android 5.0 (API 21) or newer and OpenGL ES 3.0.

![Main menu](Docs/screenshots/menu.jpg)
![Character select](Docs/screenshots/select.jpg)
![In game](Docs/screenshots/game_look.jpg)

## Features

- **Main menu**: PLAY (continues your save, or starts a new game if there is none), NEW GAME, SETTINGS and QUIT. The background is intentionally empty black; a real background is coming later.
- **Character select**: a 3D turntable on black with < > arrows; drag to rotate. It shows the live vertex, triangle and bone counts.
- **Characters**: 4 realistic humans, each with 53 bones (Unreal-mannequin bone names):

  | Character | Vertices (full detail) | Triangles | Vertices sculpted | Low-detail vertices |
  |---|---|---|---|---|
  | Marcus | 171,763 | 332,032 | 155,080 | 22,811 |
  | Aiko | 166,480 | 320,552 | 151,146 | 21,247 |
  | Dante | 156,120 | 299,904 | 143,417 | 20,459 |
  | Elena | 187,340 | 358,216 | 164,202 | 24,647 |

- **World**: procedural terrain only, with no trees or props. It's 1 km × 1 km with a gentle meadow at the spawn point, rolling hills and ridged snowy mountains around the edge. Grass, dirt, rock and snow are blended by slope and height. It has a sky with a sun, distance fog, and real-time sun shadows.
- **Animation**: procedural human motion.
  - Idle: breathing, a slow weight shift and small head movements.
  - Walk and run: the stride comes from the leg length so the feet don't slide. Knees bend during the swing, the heel strikes and the toes push off. The arms swing opposite to the legs, the pelvis twists against the chest, and the body bobs and leans forward when running and into turns.
- **Controls**:
  - Left joystick: up moves forward, down backward, left and right strafe, all relative to the camera. The character turns smoothly toward where it's going. Push the stick fully to run.
  - Drag on the right side to look around.
  - **CAM** switches between the follow camera and the free camera. In free cam the stick flies the camera and dragging looks around.
  - **CHAR** switches character. **II** pauses (Resume / Settings / Main Menu). The Android back button also works.
- **Settings**, laid out like the reference image:
  - Graphics: resolution scale, level of detail, shadows, anti-aliasing (FXAA / MSAA 2x / 4x), FPS limit, V-sync, view distance, brightness, contrast, saturation.
  - Controls: look sensitivity, invert Y, joystick size, left-handed layout.
  - Gameplay: default camera, field of view, FPS counter.
  - Audio: coming soon.
  - Buttons: SAVE CHANGES, RESET TO DEFAULT, DISCARD CHANGES.

## Repository layout

| Path | What it is |
|---|---|
| `Game/src` | C++17 game: `main.cpp` (app, rendering, screens, input), `character.*` (mesh loader and animation), `terrain.h`, `ui.*`, `shaders.h` |
| `Game/assets` | Data packed into the APK: `.zmesh` characters, textures, Oswald font |
| `Game/build.sh` | Builds and signs `dist/Zumiez.apk` |
| `Game/tools/posetest.cpp` | Desktop tool: poses a character with the game's animator and writes an OBJ |
| `Game/tools/host` | Desktop harness that renders the real game screens offscreen with Mesa (the screenshots above) |
| `Tools/blender/make_characters.py` | Character generator (Blender + MPFB2) |
| `Assets/Characters` | Rigged `.glb` files (import into Blender or Unreal), previews and stats |

## Building the APK

You need the Android NDK (r30 was used), Android SDK `platforms;android-34` and `build-tools;34.0.0`, and JDK 17. All three are in the [Tools release](https://github.com/JebetrexxMC/Zumiez/releases/tag/Tools) or come from the Android SDK manager.

```bash
NDK=~/tools/android-ndk-r30 SDK=~/tools/sdk ./Game/build.sh
# -> dist/Zumiez.apk (signed with a generated debug key)
adb install -r dist/Zumiez.apk
```

## Character pipeline

The characters are generated with Blender 5.3 and MPFB2, using the CC0 MakeHuman system assets.

```bash
blender -b --factory-startup -P Tools/blender/make_characters.py -- build_assets Marcus Aiko Dante Elena
```

For each character the script:

1. Builds the body, clothes, hair, eyes, eyebrows and eyelashes, with the game-engine rig (53 bones) and the MakeSkin materials.
2. Subdivides the body twice and the clothes and hair once, then runs a sculpt pass that moves every vertex to add skin and cloth micro-detail. That's where the 140,000+ edited vertices per character come from.
3. Writes the game mesh (`.zmesh`, full detail plus a low-detail `_lod1`), the textures, a rigged `.glb`, a JSON report and a Cycles preview render.

## Notes

- The game uses the Android NDK directly (NativeActivity + OpenGL ES 3) and has no engine dependency. The Unreal Engine source repository could not be accessed from the build environment (GitHub returns 403 because of the EpicGames organization's access rules), and building Unreal for Android isn't practical there. The rigged `.glb` characters in `Assets/Characters` import straight into Unreal Engine or Blender if you want to move to Unreal later.
- Audio isn't implemented yet.

## Credits

- Human models, clothes, hair and skin: [MakeHuman system assets](https://static.makehumancommunity.org/assets/assetpacks/makehuman_system_assets.html), CC0. Built with [MPFB2](https://github.com/makehumancommunity/mpfb2).
- Font: [Oswald](https://github.com/google/fonts/tree/main/ofl/oswald), SIL Open Font License (`Game/assets/fonts/OFL.txt`).
- [stb_image, stb_truetype, stb_image_write](https://github.com/nothings/stb), public domain / MIT.
- Android `native_app_glue`, from the Android NDK (Apache 2.0).
