# Zumiez: full handoff for the next developer / AI

This folder is the working state of the project, so anyone (human or AI) can continue without the earlier
conversation. Everything here is also in the repo itself. This file explains what is where, how to build and
test it, what each system does, and what is still open.

Current version: **0.12.9** (versionCode 22). See the README "What's new" sections for 0.12.3 - 0.12.9. Releases: https://github.com/JebetrexxMC/Zumiez/releases
(the APK is a release asset only. At about 126 MB it is over GitHub's 100 MB file limit, so it is not in git).

## 1. What the game is

A native Android 3D survival / exploration game written from scratch in C++17 + OpenGL ES 3.0, running as a
`NativeActivity` (no Java game code, no Unity / Unreal). One universal APK has armeabi-v7a and arm64-v8a.

- Realistic characters (Blender 5.3 + MPFB2 / MakeHuman CC0), about 300k vertices at Ultra, 3 LODs, skinned on
  the GPU. A roster of survivors; index 1 Aiko and 3 Elena are female (used for voice selection).
- Open world: the Chukotka coast (Russia, near Alaska) from the real elevation export `terrain-4904.stl`,
  reshaped into a 24.7 x 19.4 km single landmass with layered relief, open sea all around, beaches.
- Sky: round-planet atmosphere (Earth atmosphere diagram in `references/other/earth_atmosphere.jpg`), sun,
  moon, stars, two volumetric cloud layers, sun rays, texture lens flare.
- Weather: cloud cover that drifts over hours, rain with wet ground and mud puddles, overcast lighting.
- Cloud shadows on everything (RDR2 references in `references/rdr2_sky/`).
- Water: waves, reflections, sun glint, caustics, swimming, diving, underwater murk and light shafts, drowning.
- Survival HUD (health, food, water, stamina, temperature), hotbar, inventory, held items (ice axe, apple...),
  climbing, falling / ragdoll, radar, RE4-remake-style pause menu, settings (graphics, audio, controls).
- Audio: own software mixer + OpenSL ES, 238 generated sounds (ambience, 22 footstep surfaces, breathing male
  and female, birds, water).
- Adaptive performance (render scale + effect level to hold 30 / 60 / 120 fps).

## 2. Repository layout

```
Game/
  build.sh                 builds dist/Zumiez.apk (both ABIs), signs with Game/debug.keystore (generated, git-ignored)
  java/                    ZumiezActivity.java: thin NativeActivity subclass (fullscreen / immersive)
  src/
    main.cpp               the game (~3200 lines): state struct `g`, settings, saves, weather, rendering, game
                           logic, UI screens, input, Frame()
    shaders.h              all GLSL (ZLIGHT_COMMON lighting + fog + cloudSh(), skin, prop, terrain, grass,
                           water, clouds, cloud shadow, sky, post, lens flare, sun rays, UI)
    clouds.h               tileable 64^3 3D cloud noise texture (Perlin-Worley + Worley octaves)
    terrain.h              heightmap loading (assets/map/terrain.hm), groundAt(), chunk meshes / LOD, sea level
    grass.h                streamed grass tiles
    props.h                procedural meshes (items, rocks...)
    character.cpp/.h       .zmesh loader, skeleton, procedural + .zanim animation, AnimState (stamina, mood...)
    ui.cpp/.h              immediate-mode UI (text with stb_truetype, buttons, sliders)
    audio.cpp/.h           mixer: 48 kHz stereo, buses AMB / SFX / VOICE / UI / UNDER, looping voices, smoothed
                           gain / pan / pitch, underwater low-pass, stb_vorbis decoding, OpenSL ES output
    gameaudio.inl          game sound logic (namespace gaud), included by main.cpp after LoadAsset()
    birds.inl              visible bird flocks (namespace birds): models, state machine, flocking, sounds
    scatter.inl            instanced world scatter (namespace scatter): taiga trees, flowers, rocks, corals,
                           river centre lines (map/rivers.txt), trunk / boulder collisions
    tips.h, zmath.h, gl_util.h, third_party/ (stb_*, stb_vorbis.c)
  assets/
    characters/*.zmesh     characters (3 LODs each)
    anim/run.zanim         DayZ RTM run converted (Tools/dayz)
    map/terrain.hm         heightmap: "ZHM2", int W, H, float cell, x0, z0, float scale, then W*H int16 (* scale m)
    map/rivers.txt         river centre lines: "R half_width bed n" + n lines "x z" (world metres)
    terrain/               ground textures
    audio/*.ogg + index.txt   every clip name (the game loads the list from index.txt)
    ui/flare.png, icons, fonts/Oswald.ttf
  tools/host/              desktop test harness (see 5.)
Tools/
  map/make_map.py          terrain-4904.stl -> Game/assets/map/terrain.hm
  audio/make_sounds.py     synthesises all sounds with numpy, encodes them with FFmpeg (libvorbis)
  ui/make_flare.py         lens flare atlas (round ghosts, discs, veil, sun glow)
  ui/make_icons.py, make_tips.py
  blender/make_characters.py   character builder (Blender + MPFB2)
  dayz/rtm*.py, mocap/bvh2zanim.py, textures/paa2png.py
Docs/screenshots/          README images; lens flare reference is flare-76254.jpg at the repo root (copy in Workspace/references/other)
Workspace/                 this folder: HANDOFF.md, scripts/, references/
```

## 3. Toolchain setup (Linux x86_64)

`scripts/setup_toolchain.sh` installs everything into `~/tools`:

- Android NDK r30 (from this repo's `Tools` release: `gh release download Tools -R JebetrexxMC/Zumiez -p android-ndk-r30-linux.zip`)
- JDK 17 (Adoptium) in `~/tools/jdk`
- Android SDK command line tools + `platforms;android-34` + `build-tools;34.0.0` in `~/tools/sdk`

Python 3 with numpy, scipy, Pillow; FFmpeg (8.x used) with libvorbis for sounds. g++ and Mesa (EGL / GLES,
llvmpipe) for the desktop harness.

The terrain source `terrain-4904.stl` is in `terrain-4904.zip` at the repo root (also on the Tools release).

## 4. Build

```
export JAVA_HOME=~/tools/jdk PATH=~/tools/jdk/bin:$PATH
NDK=~/tools/android-ndk-r30 SDK=~/tools/sdk ./Game/build.sh      # -> dist/Zumiez.apk
```
build.sh compiles main, character, ui, audio for each ABI and links `-landroid -lEGL -lGLESv3 -lOpenSLES -llog -lm`.
Bump `android:versionCode` / `versionName` in build.sh and `kVersion` in main.cpp for each release.

Regenerate assets when their tools change:
```
cd /tmp/t4904 && unzip -o /path/to/terrain-4904.zip && python3 Tools/map/make_map.py terrain-4904.stl   # map
python3 Tools/audio/make_sounds.py            # all sounds + index.txt (or: make_sounds.py step bird ...)
python3 Tools/ui/make_flare.py                # flare atlas
```
make_map.py options: env `STRATA_K` (terrace strength, default 1).

## 5. Testing without a phone: the host harness

`Game/tools/host/harness.cpp` includes main.cpp with a small Android shim and renders off-screen with Mesa:
```
cd Game && g++ -std=c++17 -O2 -Itools/host -Isrc tools/host/harness.cpp src/character.cpp src/ui.cpp src/audio.cpp \
    -lEGL -lGLESv2 -lpthread -o /tmp/zharness
cd /tmp && EGL_PLATFORM=surfaceless /tmp/zharness <repo>/Game/assets <mode> [args]
```
Modes: slopetest (0.12.9: leg reach downhill + small-bump climbing, no rendering) menu settings select face anim mapdump sea under hud sky bgshot stripes loading weather fall clouds
cloudview flare audio game. Images go to `/tmp/z_*.png`. Rendering is software (llvmpipe), so a mode takes
a few minutes (`audio` about 18 min for 46 s).

- `mapdump` writes `/tmp/mapdump.bin`; `python3 Workspace/scripts/map_preview.py` turns it into
  `/tmp/map_preview.png` (copied to Docs/screenshots/map_preview.png).
- `scripts/hillshade.py` renders a hillshade of a saved height array (`/tmp/map_h.npy` from make_map.py debug).
- `audio` records the game mix to `/tmp/z_audio.wav` (stand on the beach, walk, sprint until exhausted, recover).
  Check with `ffmpeg -i /tmp/z_audio.wav -lavfi showspectrumpic=s=1400x500 spec.png`.
- `clouds` also dumps the cloud shadow map (`/tmp/z_cloudsh*.png`).

## 6. Systems in detail

### Rendering (main.cpp RenderScene, shaders.h)
- Texture units: 0, 1 material; 2 sun shadow map; 5 3D noise; 6 cloud image; 7-10 terrain; 11 cloud shadow.
- ZLIGHT_COMMON: sun + hemisphere ambient, PCF shadows, `cloudSh(worldPos)` (projects the point along the sun to
  the 1000 m plane and samples the cloud shadow map), `finish()` = aerial haze (gradual curve, slightly darker
  inside cloud shadows), underwater fog, ACES tone map.
- Clouds: two layers on a spherical shell (R = 6371 km), drawn at reduced resolution into an RGBA8 target and
  reused across frames; with ADAPTIVE PERFORMANCE the cached image is reused only while the view is unchanged
  (0.6.0 fix for clouds sliding with the camera).
- Cloud shadow map: 256 x 256 R8 covering 16 km around the player, snapped to texels, re-rendered every 4th
  frame or after moving far. Shader = cloud FS prelude + `kCloudShadowMain` (optical depth through both layers
  along the sun direction, T = exp(-od*0.032*0.12), mix(0.15, 1, T)).
- Lens flare: `lensFlare()` uses flare.png cells, 8 round coloured ghosts, 3 faint discs, veil; fades with overcast.

### Weather (main.cpp: Weather struct `g.wx`)
- `WeatherCoverWant(hours)`: smooth noise with 7 h and 2.5 h periods; rain pulls cover to 0.93 from 1.5 h before
  to 1 h after a shower; the first day stays at most 0.42 until 14:00. `g.wx.cov` follows it at 0.7 per hour.
- `Overcast()`, `CloudCoverage() = 0.04 + 0.90 * cov^1.4`, `CloudDark()`; ComputeEnv greys the light with
  max(rain, Overcast * 0.55). Rain is rolled by `RollRain`; wetness and puddles build and dry.
- `g_covOverride` (harness) forces a cover value. Saved with the game (SaveWeather / LoadWeather).

### Map (Tools/map/make_map.py)
24.7 x 19.4 km, 20 m cells, one connected landmass (the strait in the source is filled), few islets, river
valleys cut into open segments, 2-octave ridged mountains with softened creases, domain-warped large forms,
hill bands weighted against fields, terraced strata. 0.7.0: alpine massifs (sharp ridged peaks up to ~1000 m in the big-mountain mask), scattered islands and one
big island offshore (terrain.h `islandHeight`, `edgeCut` breaks the map edge into bays), and three rivers
(least-cost Dijkstra from valley sources to the sea on a 60 m grid, Chaikin-smoothed, carved to -2.8 m / -1.6 m
with gorge walls; written to rivers.txt). Spawn avoids rivers. Spawn at
(0, 0) in a valley on the west side. Caves are impossible in a heightmap (one height per x, z); they need
separate cave meshes (TODO).
0.8.0: alpine term halved and heights above 330 m compressed (peak ~489 m, was ~1019 m), ridge domain warp,
rivers with multi-scale meanders, variable width (rivers.txt lines are "x z halfwidth", every 3rd point), cut
banks / point bars / gravel bars / floodplain terraces, then hydraulic droplet erosion + thermal weathering in
`Tools/map/erode.c` (compiled on the fly to /tmp/zumiez_erode.so, `ERODE_N` env = droplets). Regenerate with
`python3 Tools/map/make_map.py terrain-4904.stl` (~30 s). Terrain shader keeps photo detail far away
(far/mid detail block, triplanar rock 38/150 m) - alpine 225-290 m, snow 345-480 m.

### Birds (birds.inl)
- Species GULL / BUNTING / RAVEN (`kSp`: size, speed, flap rate, wariness, glide share, flock size). Models are
  built from props::Mesh pieces; 8 poses (6 flap frames, glide, folded) in one VAO per species.
- Flock state machine PERCH -> ALERT -> TAKEOFF -> FLY -> LAND. Scare radius (5 + 3.2 * player speed) * wary + 2,
  the alarm spreads between neighbours. Gulls orbit over the shore, buntings bound, boids separation / alignment,
  `FindSpot` picks a landing spot (beach for gulls, grass for buntings, inland for ravens).
- Up to 4 flocks within 50 - 260 m, despawn beyond 420 m; fewer at dusk and in rain. Harness mode `birds`.

### Scatter (scatter.inl)
- Layers (tile size / range): trees 128 m / up to 1000 m (min with the view distance), flowers 24 m / 62 m,
  rocks 64 m / 380 m, corals 32 m / 90 m. Tiles are built with a time budget each frame next to StreamGrass,
  placement is a hash of the tile (deterministic). Quality follows the grass setting (`ScatterQ()`).
- `ForestAt(x, z, h, slope)`: slopes, rough ground and height raise the forest density, low-frequency noise makes
  groves on flat fields and clearings; tree line 255 m +- 45 m; no trees within 7 m of a river.
- Flowers only where slope < 0.075 and the forest is thin, in ~14 m patches of one species.
- Rocks: river beds and banks (`RiverDist`), slopes, scree, beaches, sea floor. Corals: sea floor -1.8 to -16 m,
  reef noise, not near river mouths.
- Rendering: `kScatterVS` (per instance position/scale, yaw, sway, y squash, tint + gloss; vertex colour alpha > 0.9
  marks tinted parts) + `kPropFS`. Near trees full mesh (< 150 m), far tiles `TREE_FAR` silhouettes.
- 0.8.0 trees (`kTreeVS/kTreeFS`, `scatter::DrawTrees`): kinds SPRUCE, PINE, LARCH, OAK, STUMP, LOG, 3 LODs each,
  built procedurally in scatter.inl (bark tubes + crossed photo spray cards) from `Game/assets/trees/foliage.png`
  (texture array: spruce, pine, oak, larch sprays) and `bark.jpg` / `bark_n.jpg` (spruce, pine, oak, stump, log),
  made by `Tools/trees/make_tree_textures.py <polyhaven dir>`; stump.zms / log.zms (ZMS1: nv, ni, pos/nrm/uv,
  u16 indices) from `Tools/trees/make_tree_meshes.py` (decimated Poly Haven scans, needs pyfqmr). Source assets
  (CC0, polyhaven.com): fir_tree_01, pine_tree_01, island_tree_02, tree_stump_01, dead_tree_trunk,
  jolcham_oak_bark_01. LOD per 32 m subcell; harness mode `trees` shoots each kind close up. Tree line 230 + 40 fbm.
- `scatter::Collide(pos, r)` pushes the player out of trunks and boulders. Harness mode `nature` (forest, flowers,
  rivers, corals, peaks screenshots).

### Audio (audio.cpp + gameaudio.inl + Tools/audio/make_sounds.py)
- Clips load on a background thread from `audio/index.txt`; `gaud::Clip(name)` returns -1 until loaded.
- Ambience loops: amb_wind_calm / strong (altitude, rain, overcast), amb_grass, amb_beach (48 s: 6 waves x 8 s,
  uprush hiss and backwash; volume from distance to the shore found by `ScanShore()`), amb_surf_far, amb_rain,
  amb_underwater (B_UNDER bus, not muffled; everything else low-passed when the camera is under water).
- The terrain shader's swash line uses `uSwash`, computed from the playing beach clip position, so the foam run-up
  matches the sound.
- Footsteps: `Surface()` classifies 22 surfaces from height, slope, noise patches, wetness / rain, the wave swash line and water depth; steps fire
  on animation phase crossings (walk step_*, run run_*), landings play land_* plus a grunt.
- Voice by gender: v{m,f}_breath_run / _breath_exhaust loops, _breath_recover, _hurt, _land, _gasp, _drown.
- Birds: positional one-shots (song, chirp, gull near the coast, raven inland, wing flaps), random timing, daytime.
- Events from game code: `gaud::ev.splash / land / hurt / eat / drink / click`. `gaud::Update(dt, eye, camYaw)`
  runs once per frame at the end of Frame(). Volumes from Settings volMaster / volAmb / volSfx / volVoice.

### Performance
Adaptive performance measures frame time against the target fps: render scale first (down to 50 %), then effect
level (cloud updates, ray steps, shadow filtering, grass density). Detects 60 Hz screens.

## 7. Open TODO / ideas
- Trees in the sun shadow map (only the character casts sun shadows now; clouds shade everything).
- River water at its own height (rivers are carved to sea level now, so they run through gorges in the hills).
- Birds perching in trees; animals.
- Caves / overhangs as separate meshes placed into the heightmap terrain.
- Rain shafts under dark clouds in the distance (RDR2 reference `maxresdefault__3_.jpg`).
- More animations (only procedural + one RTM run), more items, crafting, animals.
- Unreal Engine was requested but cannot be used: EpicGames/UnrealEngine needs an Epic-linked GitHub account
  (403), is far too large, and this project is a custom engine.

## 8. Conventions used so far
- Commits end with `Co-authored-by: Perplexity <noreply@perplexity.ai>`.
- Release notes end with the Perplexity "Created with" footer.
- README has a "What's new in X" section per release; screenshots go to Docs/screenshots.
- The user writes requests as long run-on messages; collect every point, ship them together in one release.

## 9. Session history (short)
- 0.3.x: grass, sun rays, survival HUD, inventory, DayZ RTM run, volumetric clouds, stars.
- 0.4.0: round-planet sky, layered clouds, rain + puddles, ice axe climbing, held items, loading screen.
- 0.5.0: Chukotka map, sea, diving, adaptive 120 fps, RE4 pause menu, texture flare, ragdoll falls.
- 0.6.0: audio (238 sounds), weather system + cloud shadows, one-landmass layered map, round-ghost flare,
  adaptive-performance cloud fix, this Workspace folder.
- 0.7.0: visible bird flocks, islands + big offshore island, alpine snow peaks (forest photo), taiga trees,
  wild flowers, three rivers with rocks, corals.
- 0.8.0: photo-textured trees (spruce, pine, larch, oak) + stumps and logs, eroded terrain, natural rivers,
  sharper far terrain textures, main peak halved.

## 0.9.0 (misty dusk, rocks, DOF, presets)
- Night mood `env.mood` (0..1, ComputeEnv): blends env toward the misty grey-green moonlit look after sunset, scaled by moon height and sun afterglow; `env.mist` drives ground fog. Always dusk (`Settings::dusk`, default off): `g.tod` locked to `kDuskTod` (18.45) in UpdateGame; ComputeEnv overrides env (moon fixed ~32 deg up, moon light, grey-teal fog); weather cover fixed 0.62, never rains.
- Moon: `assets/sky/moon.jpg` (NASA LROC equirect, 1024x512), sky shader `uMoonOn/uMoonTex/uMoonR` (drawn after clouds so never hidden); clouds part around it (`uMoonDir/uMoonClear`). Post rays use the moon when dusk.
- Ground mist: `uMist/uMistY/uMistGlow` in ZLIGHT_COMMON finish() and in the sky shader; `MistDensity()` in main.cpp.
- Post: scene depth is now a texture (`g.sceneDepth`, MSAA resolves depth by blit); `uDof/uFocus/uNF` 16-tap DOF (sky stays sharp); `uGrade` dusk colour grade.
- Settings: `preset` (0 PERFORMANCE = shader effects off via `PerfMode()`, 1-4 LOW..ULTRA, 5 CUSTOM; `ApplyPreset`), `dof`, clouds 3 = ULTRA (64 steps). Settings file version 4.
- Rocks: `Tools/rocks/make_rocks.py` -> `assets/rocks/rock{0,1,2}_{lod}.zms`, `rocks.jpg/rocks_n.jpg`; `scatter::DrawRocks`; capsule collision per variant in `scatter::Collide` (player radius 0.34, also while swimming).
- Terrain textures 1024 from Poly Haven: `Tools/terrain/make_ground.py` (colour-matched to the old 512 set).
- Breathing sounds removed (gameaudio.inl, audio index, make_sounds.py).
- Harness mode `dusk`: moon shot, rock close-up + collision check, first person DOF.
- Post filter looks (`Settings::look`, `sharpen`, `grain`; `kLook` table in RenderScene): X-PostProcessing-Library ports (SharpenV3, GlitchRGBSplit, BleachBypass, LensFilter, WhiteBalance) and CorgiFX CanvasFog (`assets/fx/fognoise.jpg`, needs scene depth). All off in PERFORMANCE.

## 0.10.0 (regional weather, map screen, world shadows, cloud TAA)
- Weather: `WxField(x,z,hours)` in main.cpp is a drifting regional field (cover/rain/fog/heat); `BuildWxTex` uploads 64x64 over 48 km to unit 14 for the clouds and the map radar. Test overrides g_rainOverride / g_fogOverride / g_heatOverride / g_covOverride.
- Clouds: per-frame jitter + `kCloudTAAFS` history resolve; quadratic step spacing when the camera is inside a layer (fixes blocky low clouds at mountains). Ultra = 1/1.5 res, 96 steps, extra erosion + 3rd scattering octave.
- World shadows: second shadow map (unit 15, 1024/2048) drawn from trees, rocks, flowers, coral and the character; `shadowAll()` in ZLIGHT_COMMON. Grass receives but does not cast.
- Map: src/map.inl (namespace zmap) builds terrain-matched tiles incrementally (LRU 240); Screen::Map with drag/pinch, waypoint (waypoint.txt), radar overlay and forecast. Harness modes `v10` and `map10`.
- Settings rows scroll by drag (a.settingsScroll), scissor-clipped.

## 0.11.0 (snow, wind, ice axe mocap, post effects, Android tiers)
- Weather: `wx.temp` (WxTemp + lapse 0.012 C/m), `snowFall`, `snow` (cover), `snowY`, `blizzard`, `wind`, `windDir`. Test override `g_snowOverride`. Snow replaces rain; clouds drift with `g.cloudClock` (wind-scaled).
- ZLIGHT_COMMON: far horizon shadow map `fshadowAt` (unit 13, `progTerrainSh`, refresh every 10 frames), `snowCover`, SSR `ssr()` (unit 6 colour, 14 depth; scene depth ping-pong), `ditherFade` (Bayer 4x4), `tonemap()` (uTonemap ACES/Hable/Reinhard), atmospheric scattering (uScatter).
- Post: SMAA-lite (uFxaa == 2), contact shadows, screen-space RTGI, volumetric fog via world/far shadow maps (units 15/13), LUT strip 256x16 (unit 4, `BuildLut`), heat haze, cos^4 vignette. `kFsrFS` = simplified FSR1 EASU + RCAS when scene res < screen.
- Snowflakes: `kSnowVS/kSnowFS` (GL_POINTS, soft discs); rain streaks keep `kRainVS`.
- Wind: `windGust()` shared by grass / scatter / tree VS (`uWindV` = dir.xy, strength), `SetWindUniforms`.
- Grass: casts into the world shadow map (`progGrassSh`); instances are now 6 floats (x, y, z, w, dy/dx, dy/dz), attribute 3 = ground gradient so blade roots follow the slope.
- Scatter: `terrain::groundUnder(x, z, r)` (min over footprint) and `groundAtStride` (coarse LOD triangles) used for trees, stumps, logs, rocks, flowers, coral.
- Animation (character.cpp): `kAxeSwing` (CMU 86_04 mocap, right hand rel. shoulder), `AxeSwingHand(u)`; AnimState `axeTrac` (game: > 40 deg traction, < 37 deg cane), `axeTracW`, `axeU`, `axePlants` (gameaudio.inl plays a pitched step_<surface> per plant). Cane grip in `HeldMatrix` (kind 3). Exhausted head: `headComp` now drops the head + breath heave. Harness `anim 0 climb|cane|tired`.
- Audio: `amb_grass` regenerated (pink noise body + sparse low-passed rustle grains, < 3.5 kHz), gain 0.26 tied to `wx.wind`.
- Android: `GpuTier(GL_RENDERER)` (0..3, from the user's GPU list) -> first-run preset in `ApplyDeviceDefaults`; `ThermalThread` (AThermal via dlsym + /sys/class/thermal zones) -> `g.thermal` raises `perf.level`; `FxCut(level)` drops RTGI (1), SSR (2), volumetric fog (3).
- Settings file version 5 (new fields vignette, upscale, ssr, tonemap, lut, farShadows, contactSh, rtgi, heatHaze, dither, volFog, scatterAtm, windFx; aa 4 = SMAA).
- Harness mode `v11` (env V11=sunrise,puddle,snow,grass,settings to pick shots).
- Not usable: EpicGames/UnrealEngine (403, needs an Epic-linked account; custom GLES engine anyway), JebetrexxMC/UnrealEngine does not exist. malisx2 (Mali Vulkan driver) is not loadable by an app; oshi / chillout / cpu_monitor were used as ideas only.

### 0.11.0 follow-up (map, density, bloom/DOF)
- terrain.h: heights > 140 m compressed x0.78 in loadMap; flood fill keeps only the largest land component of the export (others sunk to -4.5 m). Open-ocean mask (`MapData::ocean`, flood fill from the border over h < -3.2, blurred r14) is filled with procedural hills, then `mainlandCoast()` (star-shaped superellipse, direction-dependent radius + fbm) carves the organic coast (650 m shore belt). `setRiverMouths()` (called from main after loadMap with rivers.txt) carries river channels from the old coast to the new one. Scattered islands removed from islandHeight; big island moved to +8.6 km south with a lobed outline. Snow/alpine bands in shaders.h and map.inl lowered to match.
- Density: grass::QualityFor ~55 %, forest ForestAt*0.52, flowers dens*0.55.
- Post: sun rays 0.28+0.45*dusk, 12/24 steps; flare x0.6, glow 0.7, veil 0.1; DOF 1.4/2.4 px, 8 taps, far blur from f+20..f+280, off at perf.level >= 1.
- Ice axe: as.climb when axe held and slope > 24 deg (gA = grade along facing when moving, full slope when standing); traction at > 38 deg = two-handed brace (character.cpp: right hand path planted/lift/stab, left hand 0.24 m down the shaft), HeldMatrix uses the cane/brace frame for both (shaft tilt 0.35 -> 0.75). Axe cycle holds still while standing. Stamina drain only while moving.
- Sea murk: finish() in ZLIGHT_COMMON applies absorption along (eye path in water + depth) for any fragment below sea level when the camera is above; terrain's own depth fade removed (caustics kept). Water alpha 0.66, opaque by 220 m.
- Rocks: kRockN = 16 types (kRockT: scale xyz, bump, freq, mud), base scan = type % 3, sculpted at load; vM.w = 1 + mud marks rocks in kTreeFS (mud colour, smoothed normal, damp spec). Types 12-15 big boulders (x1.6-2.5). Collisions scale with the type.
- Trenches: heightAt, h < -0.8: |fbm| < 0.028 grooves up to 1.3 m, patchy mask.

### 0.11.0 late additions
- Frame generation (settings.frameGen, kFrameGenFS, GeneratedFrame in main.cpp): every other in-game frame re-projects the last post image with g.sceneDepth (4-step backward fixed-point search). Post goes through g.postFbo whenever FSR or frame gen is on.
- River mask texture (EnsureRiverTex, unit 12, uRiverTex/uRiverXf) from scatter::rsegs + terrain mouths; used for river ripples (kWaterFS), river caustics, and to keep swash/foam/pebbles off river banks (kTerrainFS).
- Swash sheet + foam lace + pebbles in kTerrainFS (uSwash, uSwashV = gaud::SwashVel()). Beaches flattened around sea level in terrain::heightAt.
- All high-precision shaders declare `precision highp int` (mediump int broke the integer hash h21 on 16-bit int drivers).
- Contact shadows skip the character (skin FS writes alpha uMark=0.2 in the world pass) and fade when the sun is behind the camera.
- Harness v11 shots: swash, river, fgen; `profile` mode prints shore height profiles. gaud::g_beachT overrides the wave clock.

## 0.12.0 (small map, texture tiers, no LUT / foliage wind)
- Map: terrain.h `kMapK = 1/13` (world = source x K), `kLandV = 0.16` / `kSeaV = 0.40` height scales (`vScale`), `kCoastX/kCoastZ` tighten mainlandCoast to a ~1.54 x 1.40 km mainland. `srcHeight` is the old source-metre field; `heightAt` adds world-scale detail, river carving from `rsegs` (world segments, 16 m grid `rgrid`, `riverDist`), trenches and beach flattening. All altitude thresholds (scatter, map, birds, audio, terrain shader bands, kLapse) were scaled by 0.16. Save marker M6; M5 saves are rescaled by kMapK.
- Textures: `Tools/textures/make_tiers.py` writes `Game/assets/tex{64,128,256,512,1024}/...` plus `assets/tiers.txt` (list of tiered files). `TierPath()` in main.cpp maps an asset path to the tier for `g.set.texQ` (0..4); `ReloadTextures()` re-uploads in place on change. build.sh stages assets to build/assets and drops the untiered originals listed in tiers.txt.
- PERFORMANCE preset: res 100%, perf.scale ignored and adaptive/thermal scale drops skipped for preset 0.
- Removed: color LUT (BuildLut, applyLut, uLut), wind sway on trees/bushes/flowers (uWindV). Settings file version 6 adds texQ.
- Harness: `settings`, `game` modes verified; /tmp/mt map test tool (see session) for the preview.

## 0.12.1 (underwater sun, rocks on slopes, light pause blur)
- The sea surface is drawn from below too (it used to sit inside the above-water sky block). kWaterFS under-path: refract(I, Nd, 1.333) with Nd facing the ray (the old call had the normal and the index ratio inverted, so the sun never showed); ripples softened for the refraction; sun disk + glow added in display space. Third-person pitch can reach -68 deg while g.dive (eases back to -30 after).
- Rocks: kTreeVS treats iB.y > 500 as a packed ground gradient (1000 + qx*256 + qz, 0..255 -> -1..1) and shears the rock along it (75% of the slope, max 0.95). scatter.inl places the base plane on the lowest ground under two rings of samples. Trees still pass their (now unused) sway < 1 in iB.y.
- Pause blur: 12 taps, radius 0.0045, mip 1, darken 0.62 (was mip 4, radius 0.035, 0.42).
- Harness: `rocks121` (steep slope rocks + pause), `under` now also shoots toward the refracted sun.

## 0.12.2 (the world above seen from underwater)
- The sky block now also runs when the camera is under the sea (the sea from above, snow, rain and steam are skipped there). After it, progUnderBg (now with uInvVP) fills only downward rays with the water colour. Then the sea surface is drawn from below, blended and writing depth (without depth writes a later pass painted the open sky over it).
- kWaterFS under-path: see-through inside a widened window (smoothstep(0.30, 0.62, I.y)), alpha = mix(1 - 0.68 * win, 1, murk) with murk = 1 - exp(-d * 0.025); a near-white sun glow on the real (unrefracted) sun direction, so there is no second sun.
- finish(): when under water, things above the surface get the water fog only for the in-water part of the path.
- Harness: `perfsky` (the sky in the PERFORMANCE and HIGH presets at noon and morning). Note: PERFORMANCE has clouds off by design.


## 0.13.0 (Unity 7000.0.0a7 port)
- New `UnityProject/` (ProjectVersion 7000.0.0a7 (581996e1a8f7), URP 17.7.0, ugui 7.0.0, glTFast 6.22.0). Runtime scripts in `Assets/Zumiez/Scripts/Runtime` (namespace Zumiez): ZNoise/ZTerrain (terrain.h port, verified bit-exact vs C++ heightAt at 195 points), ZWorld (Unity Terrain 257 res / 512 m tiles, MinY -32, SizeY 140, 6 splat layers, details, tree prototypes), ZMeshes (procedural trees/rocks/bush/fallback body), ZEnvironment, ZPlayer, ZAudio, ZSettings (PlayerPrefs JSON), ZGame (IMGUI screens/HUD, bootstraps via RuntimeInitializeOnLoadMethod, version "v0.13.0-unity").
- Resources: Map/terrain.bytes (= terrain.hm), Map/rivers.txt, Audio/*.ogg, Terrain/*.jpg + grass_0..5.png (cells of clumps.png), UI/icons.png (10x10 cells of 96 px), Characters/*.glb (UE bone names thigh_l, calf_l, upperarm_l, spine_02, pelvis).
- Editor: `Scripts/Editor/ZumiezBuild.cs` (Zumiez.EditorTools): Setup (URP asset, Resources/Materials ZLit/ZTransparent/ZWater/ZTerrain/ZSky, Scenes/Main.unity, player settings), BuildAndroid/BuildLinux/BuildWindows for -executeMethod.
- Compile check without a license: dotnet from `Editor/Data/DotNetSdk` against `Editor/Data/Managed/UnityEngine/UnityEngine*.dll` and `UnityEditor*.dll` modules (do not also reference Managed/UnityEditor.dll: duplicate types). Headless Unity needs an activated license ("com.unity.editor.headless" entitlement), so the in-editor steps were not run in the sandbox.
