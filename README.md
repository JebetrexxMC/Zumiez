# Zumiez

A native Android 3D game. It has realistic characters (about 300,000 vertices each at Ultra detail), a real-elevation open world (the Chukotka coast of Russia, across the Bering Strait from Alaska) with beaches, an open sea and streamed grass, sun rays, a 24-hour day/night cycle and clouds, survival stats, a hotbar and inventory, a radar, a menu screen on an empty black background, a touch joystick, drag-to-look, and third-person (over the shoulder) and first-person cameras.

One APK, `Zumiez.apk`, contains both **armeabi-v7a** (older 32-bit phones) and **arm64-v8a** (newer 64-bit phones). Android picks the right library when it installs the app. Requirements: Android 5.0 (API 21) or newer and OpenGL ES 3.0.

![Map preview](Docs/screenshots/map_preview.png)
![Taiga forest](Docs/screenshots/forest.jpg)
![Flower meadow](Docs/screenshots/flowers.jpg)
![River](Docs/screenshots/river.jpg)
![Corals](Docs/screenshots/corals.jpg)
![Gulls taking off](Docs/screenshots/birds.jpg)
![Cloud shadows](Docs/screenshots/cloud_shadows.jpg)
![Broken cumulus weather](Docs/screenshots/weather_clouds.jpg)
![Beach](Docs/screenshots/beach.jpg)
![Swimming](Docs/screenshots/swim.jpg)
![Underwater](Docs/screenshots/underwater.jpg)
![Pause menu](Docs/screenshots/pause.jpg)
![Loading screen](Docs/screenshots/loading.jpg)
![Volumetric clouds](Docs/screenshots/clouds_noon.jpg)
![Rain and mud puddles](Docs/screenshots/rain.jpg)
![Held item and action buttons](Docs/screenshots/hold.jpg)
![Sunset clouds](Docs/screenshots/clouds_sunset.jpg)
![Night stars](Docs/screenshots/night_stars.jpg)
![HUD, grass and radar](Docs/screenshots/hud.jpg)
![Sunrise rays](Docs/screenshots/sunrise.jpg)
![Inventory](Docs/screenshots/inventory.jpg)
![In game](Docs/screenshots/game_idle.jpg)
![First person](Docs/screenshots/game_fpp.jpg)
![Night](Docs/screenshots/game_night.jpg)
![Face](Docs/screenshots/face.jpg)

## What's new in 0.13.0 (Unity port)

- **The whole engine rebuilt for Unity 7000.0.0a7** (`unityhub://7000.0.0a7/581996e1a8f7`, URP 17.7) in the new `UnityProject/` folder. The native Android build in `Game/` is unchanged.
- Terrain, rivers and ground types are a bit-exact port of terrain.h (same heights to 0.0000 m over 195 test points), drawn with Unity Terrain tiles with the same dirt / grass / meadow / rock textures, grass clumps, spruce, pine, birch, rocks and bushes, and the sea.
- Day/night, seasons, weather and rain, player movement (stamina, swimming and diving, slopes, ice axe, small bump climbing), third and first person cameras, surface footsteps, ambience, survival stats, hotbar, inventory, menus and saves are ported to C#.
- **Zumiez > Setup Project** creates the URP asset, materials and scene; **Zumiez > Build Android APK / Linux / Windows** (or `-executeMethod Zumiez.EditorTools.ZumiezBuild.BuildAndroid`) builds the game. See `UnityProject/README.md`.

## What's new in 0.12.9

- **No more stretched legs going downhill.** Walking or running down a slope, the leading leg used to lock straight and over-stretch toward the lower ground, then snap back to the normal walk, every step. The ground under each foot is now read for the current pose (it was a frame behind), and the hips drop as far as needed so both feet always reach the ground with a natural knee bend. Tested on 20, 30 and 40 degree slopes: the feet stay within 1-3 cm of the ground (before: legs fully straight, feet up to 14 cm off or into the ground).
- **Careful steps on very steep descents.** You no longer sprint down 35-45 degree slopes at full speed; you slow to a careful jog / walk, like a real person, so the legs can reach the ground.
- **Climb small steep bumps.** Sand dunes, banks and little knolls that are steep for a step or two but not really high no longer stop you with "TOO STEEP - YOU NEED AN ICE AXE". If the ground ahead rises less than about 2.6 m before it levels off, you scramble up it (a bit slower), and you do not slip on low steep mounds. Real mountain faces still need the ice axe. In the test 10 of 12 small steep bumps are now climbed (before: 0 of 12).
- New harness mode `slopetest` measures leg reach downhill and small-bump climbing without rendering.

![Walking down a 30 degree slope](Docs/screenshots/downhill_walk_0129.jpg)
![Running down a 30 degree slope](Docs/screenshots/downhill_run_0129.jpg)

## What's new in 0.12.8

- **FX build: a `Shaders` folder full of .fx effects.** `Game/assets/Shaders/` now holds 50 `.fx` post effects that the game loads at runtime: Vibrance, LumaSharpen, Colourfulness, FilmicPass, DPX, Tint (Sepia), Levels, Tonemap, Clarity / Clarity2, AdaptiveSharpen, CAS, Unsharp, ImageSharpening, LocalContrast, AmbientLight, Bloom, MagicBloom, FakeHDR, Technicolor / Technicolor2, Curves, LiftGammaGain, Vignette, FilmGrain, Deband, Daltonize, ChromaticAberration and more. They are GLSL ES ports of the ReShade effects with the same uniform names (ReShade HLSL and FX11 / Direct3D 11 cannot run on Android OpenGL ES), see `Game/assets/Shaders/README.md`.
- **ReShade presets load directly.** The uploaded Once Human preset and the "Reshade improved visual" preset are in `Shaders/Presets/` as their original `.ini` files; the game reads their technique list and values. New settings: SHADER FX PRESET (OFF / ZUMIEZ / ONCE HUMAN / IMPROVED VISUAL) and SHADER FX STRENGTH. Per-pixel effects are fused into shared passes (Once Human: 12 effects in 5 passes).
- **Natural grass spread.** Grass is no longer evenly scattered: big lush and sparse regions, 4-6 m patches with open gaps, tight groups of tufts, mostly short lawn with tall patches on flat fields and taller, tuftier grass on hills.
- **Smaller compass** strip at the top of the screen (about a quarter smaller).

![Shader FX presets](Docs/screenshots/fx_presets_0128.jpg)
![Shader FX presets, second view](Docs/screenshots/fx_presets2_0128.jpg)

## What's new in 0.12.7

![Photo grass clumps around the player](Docs/screenshots/grass_0127.jpg)
![A meadow of photo grass](Docs/screenshots/meadow_0127.jpg)
![Photo flowers: lupine, fireweed, wild rose and others](Docs/screenshots/flowers_0127.jpg)
![Photo grass in spring, summer, autumn and winter](Docs/screenshots/grass_seasons_0127.jpg)

- Realistic photo grass, like DayZ clutter. The old single-colour blades are replaced by real photographed grass clumps and tufts on crossed, alpha-tested cards: 12 photo cut-outs, including dense lawn clumps, a dry clump and tall single tufts in the meadow grass. They still lean away from you, flutter a little in the breeze, cast shadows, and change with the seasons (straw in autumn, dead and snowy in winter, fresh green in spring).
- Realistic photo flowers. Every flower kind is now built in 3D from photographed parts: real flower heads, petals, leaves and stems on cut-out cards. They include corn poppy, arctic poppy, wild rose, ox-eye daisy, buttercup and dandelion, forget-me-not, fireweed and lupine spikes, cotton grass and harebell.
- The photos are CC0 scans from [Poly Haven](https://polyhaven.com) (grass_medium_01, grass_bermuda_01, celandine_01, dandelion_01, flower_empodium, flower_gazania, flower_ursinia, flower_stinkkruid, periwinkle_plant, shrub_01 and shrub_sorrel_01). Some heads are recoloured for other species. Game/tools/grass and Game/tools/flowers rebuild the atlases. DayZ's own grass textures are not in the DayZ-Source repositories (they ship inside the game files and belong to Bohemia Interactive), so they are not used.

## What's new in 0.12.6

![The four seasons from the same spot: spring, summer, autumn, winter](Docs/screenshots/seasons_0126.jpg)
![A broadleaf tree and bush in summer, autumn and winter](Docs/screenshots/trees_bushes_0126.jpg)
![The compass strip at the top of the screen](Docs/screenshots/compass_0126.jpg)

- A compass strip at the top of the screen, like DayZ. It shows bearings every 15 degrees, the letters N, NE, E, SE, S, SW, W and NW, small ticks every 5 degrees, and a red mark at the centre for where you are looking. It is semi-transparent white and fades toward its ends. It sits a little below the top edge, not in the corner.
- The minimap now shows E, S and W on its rim as well as N.
- Seasons: a new world starts in summer, then the year turns to autumn, winter and spring, 7 game days each by default, blending over the last day of each season.
  - Autumn: dry straw and russet grass. Oaks and broadleaf trees turn gold, orange, red or brown, each tree a little differently, and larches turn gold. Bushes go red, leaves start to fall, the haze turns warm grey-brown and the sky is greyer.
  - Winter: the broadleaf trees, larches and bushes are bare, and the spruces and pines turn darker. The grass is dead and brown, and it is cold enough for snow, so an old snow cover lies on the ground. The sun stays low and the air is pale blue-grey.
  - Spring: fresh, bright green grass and leaves.
  - Hot summer spells only come in summer. The temperature, snow line and cloudiness follow the season. Flowers are gone in late autumn and winter.
  - Settings > Game has new SEASON (CHANGING / SPRING / SUMMER / AUTUMN / WINTER) and SEASON LENGTH (3 / 7 / 14 DAYS) options. The pause screen shows the season next to the day.
- Shadows fade when the sun is covered. They get weaker as the sky clouds over, and when a cloud passes in front of the sun where you stand, they fade out over a second or two and come back when it has gone.
- Bushes: leafy shrubs, a big hazel-like shrub and juniper. They grow along the forest edges, in the clearings and under the trees, with a few out on the meadows. You walk through them.
- More tree variety: every kind now has several shapes, each with its own branching, height and crown.
  - Spruce: a classic spruce, a tall narrow one with hanging boughs, and a young spruce that is bushy down to the ground.
  - Pine: the tall Scots pine, and a shorter one with a lower, fuller crown.
  - Larch: a tall larch and a shorter, broad one.
  - Broadleaf: the oak, a broad, low, spreading oak, and a tall, slender linden with a narrow crown.
  - All crowns are fuller and bushier, with more branch sprays.

## What's new in 0.12.5

![The backpack fitted to Marcus, Aiko, Dante and Elena](Docs/screenshots/pack_fit_0125.jpg)
![Wearing the pack by the sea](Docs/screenshots/pack_sea_0125.jpg)
![The pond near the spawn: a calm sandy shore with no wave run-up](Docs/screenshots/pond_0125.jpg)

- A backpack is now worn automatically, modelled after the reference art. It has an olive and blue-grey canvas body with a top lid and a green front panel with pins and a patch. Orange paracord is laced and wrapped around it, with compression straps and buckles, a front pocket and side pockets. Underneath is a plaid bedroll. It also carries a flashlight in a paracord wrap, a red first-aid pouch with a white cross, a knife, a tin mug, an orange carabiner and a teddy bear hanging on the side.
- The pack is rigged to the spine bone (spine_03), so it follows the upper back through walking, running, leaning, climbing, swimming and ragdoll falls. It is fitted to each character's own body: the bind-pose mesh is measured around the spine (back, chest, shoulders, flanks), and the padded shoulder straps, sternum strap and lower webbing follow that shape.
- Apples, water, beans and bandages are packed inside and not shown. The ice axe is strapped on the outside of the pack whenever you carry it, and it moves to your hand when you hold it.
- Fabric shading: a canvas weave, a ripstop grid and wear marks that fade out with distance. Soft wrap lighting and a faint sheen keep the shaded side readable. The pack also casts shadows.
- The lower and upper clouds move more slowly.
- Pond and lake shores no longer get the sea's wave run-up and foam on the sand. The inland water mask now also covers the low banks around a pond, without ever taking a sea beach.

## What's new in 0.12.4

![The calm pond near the spawn: no waves, a mirror of the hills](Docs/screenshots/pond_0124.jpg)
![The open sea keeps its waves and now reflects the clouds](Docs/screenshots/sea_clouds_0124.jpg)

- Inland water is calm: lakes and ponds inside the mainland (like the small pond near the spawn) no longer get sea waves. When the river mask is built, the game flood-fills the water from the edge of the map. Water that can't reach the open sea counts as inland. It gets no swell, no surf or wave run-up on its shores and no beach surf sound, only faint wind ripples (a little more in the rain). The open sea outside the shores keeps its waves.
- Real sky in water reflections: the sea, rivers and lakes now reflect the clouds, the warm glow around the sun and a sharp mirrored sun on still water, instead of a plain sky gradient. Clouds are found where the reflected ray meets the cloud layer, so they show at any viewing angle. Still water mirrors a little more than the sea.

## What's new in 0.12.3

![Looking up from under the sea near the shore: no dark blocks over the sky](Docs/screenshots/under_sky_0123.jpg)
![The hills on the shore seen from just under the surface](Docs/screenshots/under_shore_0123.jpg)

- Fixed the dark square blocks over the sky when looking up from underwater. The underwater background shader worked out which way each pixel looks at low (16-bit) precision, and on phone GPUs that broke into big blocks of water colour painted over the sky. It now runs at full precision with a camera-relative ray.
- The shore, hills and trees above the water no longer turn into a dark, near-black wall when seen from underwater at low angles: the sea surface stays a little see-through close to the horizon, and far parts of the surface are less murky.
- No more thin bright line of sky at the horizon past the far edge of the sea surface while diving.

## What's new in 0.12.2

![Looking up from under the sea: sky, clouds and sun through the surface](Docs/screenshots/under_sky_0122.jpg)
![The shore seen from under the water](Docs/screenshots/under_shore_0122.jpg)

- Looking up from underwater now shows the real world above the surface: the sky, clouds, the sun and the shore, trees and hills, all seen through a water tint that gets murkier toward the horizon. The flat painted circle around the sun is gone.
- The sky and clouds are drawn while diving too. The sea surface from below now writes depth, so later passes no longer paint over it, and things above the water only get the underwater fog for the part of the view that is in the water.

## What's new in 0.12.1

![The sun seen from under the sea](Docs/screenshots/under_sun_0121.jpg)
![A boulder lying on a steep mountain side](Docs/screenshots/rocks_slope_0121.jpg)
![Pause menu with the lighter blur](Docs/screenshots/pause_0121.jpg)

- Underwater sun: the sea surface is now drawn when you dive, so you see Snell's window with the sun shining through it (the light shafts are still there). The refraction maths was fixed, and while diving the camera can look much further up (68 degrees instead of 30).
- Rocks on mountains no longer float: they lean with the slope and sit on the lowest ground under their whole footprint, so no side hangs in the air. Very big boulders stay off the steepest faces.
- Pause menu: the background is only lightly blurred now (it used to be a heavy blur).

## What's new in 0.12.0

![The smaller island map](Docs/screenshots/map_0120.jpg)
![Texture quality setting](Docs/screenshots/settings_0120.jpg)
![In game on the new map](Docs/screenshots/game_0120.jpg)

- Smaller map: the mainland is now about 1.5 x 1.4 km (it was about 20 km across). The same relief is scaled down evenly with a slightly tighter coastline, so mountains, rivers, beaches and the south island keep their natural shapes. Peaks reach about 65 m. Rivers are re-traced at the new scale, and old saves are moved onto the new map.
- Texture quality tiers: a new TEXTURE QUALITY setting (64 / 128 / 256 / 512 / 1024). Every asset texture (terrain, trees, grass, rocks, sky, effects, characters) has a copy in `Game/assets/tex64`, `tex128`, `tex256`, `tex512` and `tex1024`, made by `Tools/textures/make_tiers.py`. Presets pick a tier: PERFORMANCE 64, LOW 128, MEDIUM 256, HIGH 512, ULTRA 1024. Changing it reloads textures without a restart.
- PERFORMANCE keeps 100% resolution: the preset no longer drops the resolution scale to 75%, and adaptive performance never lowers the render scale in PERFORMANCE.
- Removed the color LUT and the wind in foliage. Trees, bushes and flowers are now still. Grass keeps a tiny flutter and corals still sway.

## What's new in 0.11.0

![Sunrise: horizon shadows and volumetric fog](Docs/screenshots/sunrise_0110.jpg)
![Morning haze toward the mountains](Docs/screenshots/haze_0110.jpg)
![Snowfall](Docs/screenshots/snow_0110.jpg)
![Blizzard](Docs/screenshots/blizzard_0110.jpg)
![Grass shadows](Docs/screenshots/grass_shadows_0110.jpg)
![Ice axe: piolet traction](Docs/screenshots/axe_traction_0110.jpg)
![Ice axe: piolet canne](Docs/screenshots/axe_cane_0110.jpg)
![Exhausted: head down](Docs/screenshots/exhausted_0110.jpg)
![Waves washing up the beach over the pebbles](Docs/screenshots/swash_0110.jpg)
![River caustics and ripples](Docs/screenshots/river_caustics_0110.jpg)
![Muddy rocks by the river](Docs/screenshots/rocks_0110.jpg)
![New graphics settings](Docs/screenshots/settings_0110.jpg)

- **Ice axe used for balance, not climbing**: holding the ice axe on any slope steeper than about 24° (walking or standing still), the character now uses it the way mountaineers do. On moderate slopes it is planted like a cane. On steep ground both hands grip it in front of the body: the spike is driven into the slope ahead, the body steps up past the planted axe, then it is pulled out and planted again. Standing still, the axe stays planted for support. The old overhead hand-over-hand climbing pose is gone.
- **Murkier, more realistic sea**: seen from above, the sea floor, reefs and rocks fade into blue-green murk along the light path (red light goes first), so only the shallows near the shore stay clear. The surface is also less see-through.
- **16 rock types, big and small**: the three scanned rocks now come in 16 shapes (stretched, flattened, lumpy, slab-like). Four of them are large boulders on slopes, scree and riverbanks. Rocks have caked mud on their lower sides and in hollows, damp and slightly glossy.
- **Sea-floor and river-bed trenches**: small winding trenches and runnels cut into the sandy sea floor and river beds in places.
- **New island shapes**: the mainland is no longer a square box. It now has an irregular, natural coastline with peninsulas, headlands and wide bays, and is about the same size as before. The big island to the south has a lobed, uneven outline too. The rivers that reached the old coast now wind on to the new one.
- **Only two landmasses**: the small scattered islands and islets are gone. Only the mainland and the big island remain.
- **Lower mountains**: peaks are about 15 % lower (the highest is now about 410 m instead of about 490 m). The snow line and alpine zone moved down with them.
- **Lighter vegetation**: grass is about half as dense, and forests and flower meadows are about half as dense too.
- **Frame generation (GRAPHICS > FRAME GENERATION: 2X)**: a built-in alternative to tools like Lossless Scaling. Every other frame isn't rendered. Instead, the last finished image is re-projected to the new camera position using the depth buffer, so the view turns and moves at the full frame rate while the GPU renders only half the frames. Game logic, controls and the HUD still update every frame. It works together with the FSR 1.0 upscaler and helps most on low and mid Android GPUs.
- **Waves washing up the beach**: in time with the beach sound, a thin, see-through sheet of sea water runs up the sand with a bubbly foam front, then drains back and leaves a lace of foam on the wet sand. A band of wet, shiny pebbles lines the swash zone.
- **River caustics and ripples**: rivers now have their own look. Small ripples on the surface never stop, and they act like lenses, focusing sunlight into a bright, shifting web of lines on the river bed that drifts with the current. The sea keeps its broader swell and softer shallow-water caustics. Rivers are clearer near you, and river banks get a still waterline instead of beach surf.
- **Gentler beaches**: the ground flattens out around sea level (about 1:10 instead of 1:4), so beaches are wider and the waves have room to run up the sand.
- **Shader precision fix**: every shader now declares `precision highp int`. On GPUs that run the default `mediump int` at 16 bits, the integer noise hash broke, which silently disabled the sun glitter, pebbles, foam and other noise patterns.
- **No more speckles on the character**: contact shadows skip the character (they caused dark speckles when the sun was behind the camera), and the sun glitter on the water is round instead of square.
- **Cleaner shallows**: contact shadows and screen-space GI no longer speckle the sea floor seen through the water, and the contact-shadow march uses interleaved gradient noise (smooth, low-discrepancy jitter) instead of white noise.
- **Softer bloom and depth of field, less lag**: the sun glow, god rays and lens flare are dimmer and use fewer samples (24 instead of 40 on HIGH). Depth of field is lighter, uses half the samples, and turns off by itself when adaptive performance kicks in.
- **Clouds move again**: the clouds drift with the wind. They move faster in strong wind and much faster in a blizzard.
- **Ice axe animations based on motion capture**: on moderate slopes (31–40°) the character uses the axe like a cane (piolet canne). The palm rests on the axe head and the spike is planted uphill, moved forward every second step. On steeper ground (above 40°) the character uses piolet traction. The right arm swings the axe on a path taken from CMU motion-capture chopping data (subject 86, trial 04, from the DAZ-converted set you uploaded). It winds up overhead, strikes into the slope, then pulls down on the planted pick while the left hand grabs higher. Every plant makes a sound that matches the surface (ice, rock, snow and so on).
- **Exhausted pose**: when exhausted, the head now hangs and looks down at the ground and rises and falls with each heavy breath.
- **Snow**: cold spells (after day 3) turn showers into snow, first on the peaks. Snow builds up on the ground, rocks, grass tips and tree foliage, then melts slowly once it warms up. Heavy snowfall sometimes turns into a blizzard, with dense flakes blown sideways.
- **Wind**: one wind field is shared by grass, flowers, bushes and trees. Gusts move across the land as waves, so you can watch a gust cross a meadow and then reach the trees. Wind strength comes from the weather.
- **Grass sound fixed**: the grass and leaf ambience was mostly high-frequency hiss, which sounded fizzy. It is now a soft, low rustle that rises with gusts. Energy above 3 kHz dropped from about 90 % to 4 %, the sound is quieter overall, and it follows the real wind.
- **Grass casts shadows**: every grass type and size (short, tall and seeded) now casts shadows into the world shadow map near the player, on flat ground and on hills (SHADOWS HIGH or above).
- **Floating objects fixed**: rocks, stumps, fallen logs, flowers and coral now sit on the lowest ground under their footprint, so the downhill side no longer floats. Fallen logs touch the ground along their whole length. Trees also never sit above the coarser terrain drawn far away. Grass clump roots follow the slope instead of floating on the downhill side.
- **New graphics effects** (GRAPHICS tab; each one can be switched on or off):
  - SMAA (anti-aliasing option): morphological edge anti-aliasing in the post pass, sharper than FXAA.
  - FSR upscaling: when the render scale is below 100 %, a simplified FSR 1 (edge-adaptive upscale plus RCAS-style sharpening) replaces plain stretching.
  - Screen-space reflections: puddles, wet ground and the sea reflect what is on screen (trees, the character, hills).
  - Tone mapping: ACES, Filmic (Hable) or Reinhard.
  - Colour LUT presets: Warm, Cool, Teal & Orange, Vintage and Noir colour grading.
  - Horizon shadows: a second, far shadow map makes hills and mountains cast long shadows across far valleys at sunrise and sunset.
  - Contact shadows: fine screen-space shadows where objects touch the ground.
  - RTGI (ULTRA): screen-space global illumination that adds bounce light and colour bleeding. It is a ray-marched approximation, not hardware ray tracing.
  - Heat haze: shimmer over hot ground on summer days.
  - Dithered fade: when the camera gets very close to the character or objects, they fade out with an ordered dither pattern instead of clipping.
  - Volumetric fog: light shafts through fog, mist and snowfall, using the shadow maps.
  - Atmospheric scattering: blue Rayleigh tint and a Mie sun glow on far terrain.
  - Vignette: OFF, SUBTLE (the default, softer than before) or MEDIUM.
- **Android performance**:
  - On first launch the GPU (OpenGL renderer name) is matched against the device list, and a preset is chosen to suit it. Low-end GPUs such as Mali-G52, Adreno 610 and PowerVR GE8320 get PERFORMANCE at 30 fps. Entry mid-range GPUs (Mali-G57 MC2, Adreno 619) get LOW. Upper mid-range GPUs (Mali-G78, Adreno 725, Xclipse 540) get MEDIUM. High-end GPUs (Adreno 740+, Immortalis, Xclipse 940+, Tensor G5/G6) get HIGH. You can change it at any time.
  - A thermal monitor (idea from the cpu_monitor / chillout tools) reads the Android thermal status and the CPU/GPU temperature sensors. Adaptive performance lowers the effects before the phone overheats and the system throttles it, which avoids sudden stutter.
  - Adaptive performance drops the costliest new effects first (RTGI, then reflections, then volumetric fog).

## What's new in 0.10.0

![Day fog](Docs/screenshots/fog_0100.jpg)
![Map](Docs/screenshots/map_0100.jpg)

- **Live weather that differs from place to place**: weather is now a moving field across the whole island. It can rain over the mountains while the meadow stays fine, and fronts drift with the wind. There are fine, cloudy, rain, storm, fog and summer spells (hot, clear, golden light). The time no longer always sets the weather: the same hour can be sunny one day and foggy the next.
- **Day fog from the reference photo**: daytime fog banks are a soft, warm grey (not white), with muted ambient light and colour, so the far hills fade out as in the reference.
- **Ultra clouds without pixels**: the clouds are rendered with jittered steps and a temporal resolve, so they no longer show pixels or blocks when they move slow or fast. The low clouds around mountains, which caused most of the blockiness, are now sampled finely near the camera. ULTRA adds extra detail and a third light-scattering pass for realistic, photo-like clouds. The upper cloud sheet has extra fine detail that fades out softly with distance.
- **Map screen with weather radar and forecast**: tap the minimap to open the map. Drag to explore, pinch or use +/- to zoom, and tap to set a waypoint (tap it again to remove it). The map is drawn from the real terrain, so the ground matches the world: forests, flowers, rocks, dirt, rivers and coral reefs all show. WEATHER RADAR overlays the live rain, cloud, fog and summer areas, and the forecast lists the next 24 hours with temperatures. The waypoint shows in the world and on the minimap with its distance.
- **Shadows from everything**: trees, rocks, flowers, coral and the character now cast shadows on the ground and on each other. Day shadows are sharp; moonlit night shadows are soft and faint.
- **Scrolling settings**: GRAPHICS and the other settings tabs now scroll by dragging, with a scrollbar, so every option can be reached on small screens.

## What's new in 0.9.0

![Misty dusk](Docs/screenshots/dusk_090.jpg)

- **Misty moonlit nights that change with the light**: after sunset the world slides into the cold, almost colourless grey-green haze of the reference photo, lit by a full moon that the clouds always part around. The colour is never fixed: it follows the light that is actually there, the warm afterglow of the set sun first, then the moon, brighter as it climbs; with the moon down the night stays dark. The moon uses NASA's Lunar Reconnaissance Orbiter colour map, so it shows its real seas and craters, and it gives soft rays through the mist. GAME > ALWAYS DUSK (off by default) locks the clock at that sunset-into-night moment with a cloudy, never-raining sky.
- **Filter looks and effects** (GRAPHICS > FILTER LOOK: NATURAL, CINEMATIC, HORROR, OPEN WORLD; plus SHARPEN and FILM GRAIN): effects ported from [X-PostProcessing-Library](https://github.com/JebetrexxMC/X-PostProcessing-Library) (sharpen, bleach bypass, lens filter, white balance, RGB split) and [CorgiFX](https://github.com/JebetrexxMC/CorgiFX) (canvas fog: depth fog broken up by drifting noise).
- **Ground fog and colour grade**: low mist, thick on moonlit nights and light around sunrise, glowing toward the moon, plus a cold grade with lifted blacks that fades in with the night.
- **Realistic rocks with collision**: the old flat-shaded rocks are replaced by three photo-scanned rocks ([Poly Haven](https://polyhaven.com) boulder_01, rock_07, rock_09, CC0) with normal maps and three detail levels. Every rock big enough to block you now has a hitbox shaped like the rock, so you can no longer walk through them; small stones can still be stepped over.
- **Character hitbox**: the character's body collider is wider and now also works while swimming, against trees, stumps, fallen logs and rocks.
- **Depth of field** (GRAPHICS > DEPTH OF FIELD: OFF / LOW / HIGH): sharp around the character, softly blurred far away; in first person it autofocuses on what you look at.
- **Ultra volumetric clouds** (64 steps, finer light).
- **Graphics presets**: PERFORMANCE turns the shader effects off (no shadows, volumetric clouds, sun / moon rays, depth of field, anti-aliasing or far terrain detail) for weak phones; LOW, MEDIUM, HIGH and ULTRA have the shaders on in growing quality. Changing a single option switches to CUSTOM.
- **Sharper ground**: the terrain textures are now 1024 px photo scans (Poly Haven, CC0) instead of 512 px.
- Removed the character's sprint / exhausted breathing sounds (stamina and exhaustion still work).

## What's new in 0.8.0

- **Realistic trees**: spruce, pine, larch and oak are rebuilt from real photo-scanned twig, needle, leaf and bark textures ([Poly Haven](https://polyhaven.com), CC0) instead of flat low-detail cards. Branches use crossed sprays so trees look full from every side and stay full in the distance (three detail levels). Bark has normal maps. Oaks have thick crooked limbs, root flares and broad leafy crowns; they grow in groves and alone on meadows.
- **Stumps and fallen logs**: decimated photo scans of a real tree stump and dead trunk lie on the forest floor and block you.
- **Natural terrain**: the map now goes through droplet hydraulic erosion and thermal weathering (`Tools/map/erode.c`), so slopes have gullies, ridges and fans instead of smooth perfect shapes. Ridges are domain-warped and no longer run in straight lines.
- **Natural rivers**: the three rivers meander at several scales, change width, have cut banks, point bars, gravel bars, floodplains and terraces, and no longer look like one straight carved trench.
- **Sharper far ground**: distant terrain and mountains keep photo texture detail (extra far-distance texture and rock layers, gully normals, 16x anisotropic filtering), so the horizon no longer turns into a blurry low-quality smear.
- **Smaller main mountain**: the huge peak is cut about in half (from about 1,019 m to about 489 m). Tree line about 230 to 270 m, snow from about 345 m.

![Taiga forest](Docs/screenshots/forest_080.jpg)
![Oak](Docs/screenshots/oak_080.jpg)
![River](Docs/screenshots/river_080.jpg)

## What's new in 0.7.0

- **Bird flocks you can see**: gulls on the beaches, snow buntings on the tundra and ravens inland are now real 3D birds (body, head, beak, tail, jointed wings, 8 wing poses). Flocks perch and feed, lift their heads and turn toward you when you come close (the alarm spreads bird to bird), flee in a staggered take-off burst when you get too close or run at them, fly together (separation, alignment, terrain avoidance), gulls soar and circle over the surf, buntings bound, ravens row slowly, then they land somewhere else. Wing flaps and calls are positional. They settle at dusk and in rain.
- **Islands instead of "dripping" coast**: the stretched strips along the map edge are gone. The edge now breaks into bays, capes and scattered islets, plus one bigger island (about 6 x 4.5 km, with its own hills) out at sea, well away from the mainland.
- **Alpine mountains like the forest photo** (`jplenio-forest-8705064_640.jpg`): jagged peaks up to about 1,000 m with snow caps, bare scree and rock above the tree line (about 270 m), rock on the steep faces. The heightmap format changed to `ZHM2` (scaled int16) so peaks above 327 m are no longer clipped flat.
- **Taiga forest**: spruce, fir and golden larch on hill and mountain slopes and rough ground up to the tree line, with clearings and forest edges, and only now and then a small grove out on the flat fields. Never on beaches or in rivers. Trees sway in the wind, use a light silhouette model far away, and their trunks block you.
- **Wild flowers on the flat fields**: red poppy, yellow arctic poppy, wild rose, ox-eye daisy / chamomile, buttercup, forget-me-not, fireweed, lupine, cotton grass and harebell, growing in patches of one kind with others mixed in (arctic poppy and cotton grass higher up).
- **Three rivers**: two big (80 m wide) and one small (34 m), found as least-cost paths from mountain valleys down to the sea and carved below sea level, so you can swim in them. Where they cross higher ground they run through gorges, and where they reach the coast they cut off peninsulas. Sand and gravel banks, with boulders and stones in the river beds and along the banks.
- **Corals**: staghorn, sea fans, brain corals and tube sponges in many colours on the sea floor 2 to 16 m deep around the coasts, swaying in the current; visible from the surface in the shallows and when diving.
- **Rocks elsewhere**: boulders on slopes, scree above the tree line, a few beach and sea-floor stones.
- Caves still cannot be part of the heightmap terrain (one height per point); see the TODO in `Workspace/HANDOFF.md`.

## What's new in 0.6.0

- **Sound is on**: the AUDIO tab now has MASTER, AMBIENCE, EFFECTS and VOICE sliders. A small built-in mixer (48 kHz stereo, Ogg Vorbis clips, OpenSL ES output) plays 238 sounds made by `Tools/audio/make_sounds.py` (synthesised with numpy, encoded with FFmpeg).
- **Ambience "container"**: calm and strong wind (stronger up high, in rain and overcast), grass rustle, distant surf, rain, and a muffled acoustic underwater bed with bubbles when you dive (everything else is low-passed under water).
- **Beach waves matched to the picture**: near the shore you hear each wave break and the long, rushing "shhh" hiss as it washes up over sand and pebbles, then the backwash. The foam run-up line on the sand moves in the same 8 s cycle as the sound, so what you see and hear line up.
- **22 footstep surfaces**: grass, tall grass, moss, dry grass, dirt, mud, puddle, gravel, pebbles, sand, wet sand, shallow water, wading, snow, deep snow, ice, rock, scree, wet rock, frozen ground, clay and stone slab, each with walk and run variants plus a heavier landing stomp after jumps and falls.
- **Breathing and voice**: male and female voices (Aiko and Elena use the female set). Sprinting brings heavy running breaths, then out-of-breath panting when stamina runs out, and a recovery sigh after. Also hurt grunts, landing grunts, a gasp when you surface and drowning sounds.
- **Water sounds**: splashes when you enter the sea (big for falls), swim strokes, bubbles while diving.
- **Birds**: songbirds, gulls near the coast and ravens inland call from random positions around you (positioned in stereo), mostly in daytime and not on a fixed loop, sometimes with wing flaps as one flies off. Eating and drinking have sounds too.
- **Weather system**: cloud cover now drifts on its own over hours, from clear sky through broken cumulus to overcast, and closes in before rain and breaks up after it (the first morning stays fairly clear). Overcast greys out the light and the sky, and the lens flare fades.
- **Cloud shadows (RDR2-style)**: the sun is blocked by the clouds, so the clouds cast moving shadows on the terrain, grass, dirt, characters, props and the sea's sun glint, the way the cloud shadow patches drift over hills in Red Dead Redemption 2. The shadow map is traced through the same cloud field the sky draws.
- **Map rebuilt as one landmass**: 24.7 x 19.4 km (wider than tall) in one connected area, no separate halves. The flat middle is gone: layered relief with ridges, hill bands, terraced strata and river valleys, with open fields in between. The map preview has the correct aspect ratio (no stretching).
- **Lens flare from the reference photo**: round soft coloured ghosts along the flare axis, faint large discs and a light veil, with no hexagons or streak (`flare-76254.jpg`).
- **Adaptive performance fix**: with ADAPTIVE PERFORMANCE on, the clouds no longer slide or jump with the camera. The cached cloud image is only reused while the view stays still.
- **Workspace folder**: `Workspace/` has a full handoff (`HANDOFF.md`) so another developer or AI can continue: architecture, all features, how to build and test, the tools and the reference images.
- Caves: the terrain is a heightmap (one height per point), so it cannot have overhangs or caves. Those would need separate cave meshes, listed in the TODO.

## What's new in 0.5.0

- **New map: the Chukotka coast** (Russia, near Alaska), built from the real elevation data in `terrain-4904.stl` (terrain2stl export). The 900 x 440 elevation grid becomes a 19.4 x 24.7 km play area on a 20 m grid. The coastline and land shape stay those of the real place; the inland relief is reshaped with sharper ridges and carved valleys (peaks up to about 420 m). You start in a valley on the western land mass. `Tools/map/make_map.py` does the conversion.
- **Connected edges**: the export was a square selection, so the land used to stop at a straight cut. Past each edge the terrain now carries on: the edge heights continue outward with generated hills, slope down toward the sea, and break up into a ragged coastline.
- **The sea**: open water around the map out to the horizon, with moving waves, sky reflections, sun glint and see-through shallows. The sea floor darkens with depth and has caustics. There are sandy beaches, wet sand and foam where the waves run up, and no grass on the sand. The radar shows the sea.
- **Sun on the water**: the sun reflects off the waves as a bright glint path with sparkles, and the sea floor in the shallows shows moving caustics (the bright light patterns waves focus onto the bottom).
- **Diving and underwater**: in deep water tap DIVE to swim under the surface (AIR bar, 40 s of breath, then drowning). Under water the view fades into blue-green murk (red light is absorbed first), the picture wobbles slightly, and light shafts hang down from the moving surface along the refracted sun direction. They are made differently from the sun rays in air, the way they look in real life. Looking up you see the bright surface (Snell's window).
- **Smooth 120 fps on any device**: new ADAPTIVE PERFORMANCE option (Graphics, on by default). The game measures the frame time against the chosen frame rate. When frames run late it lowers the render resolution first (down to 50 %), then trims the expensive effects: cloud updates, cloud and sun-ray steps, shadow filtering and grass density. It raises them again when there is headroom. Even at ultra settings on a high-end phone, 120 fps holds instead of stuttering, and low-end phones stay smooth at 30 or 60 fps. Terrain and grass streaming now uses a time budget tied to the frame rate. On a 60 Hz screen the game detects that 120 fps cannot be shown and stops lowering quality. The FPS counter shows the current resolution and effect level.
- **Water physics**: wading slows you down. In chest-deep water you swim (breaststroke when moving, treading water when still; sprint swims faster). Swimming drains stamina, and when stamina runs out you start drowning. The Arctic water cools your body temperature fast. You can only climb out where the shore is not too steep. Falling or tumbling into deep water ends the fall in the sea instead of on the ground.
- **Pause menu** in the style of the Resident Evil 4 remake: the game stays behind a dark blur, with a plain list on the left (RETURN TO GAME, SAVE GAME, OPTIONS, MAIN MENU, QUIT GAME). The highlighted entry is larger and white. A status line at the bottom left shows the day, time and survivor, and a line at the bottom center describes the highlighted entry. There are no controller button hints because it is touch only.
- **Ground stripes fixed**: the long stripes across the ground came from a hard grass-gap mask and a diagonal shader hash. Both are replaced, so grass thins out softly.
- **Texture lens flare**: the flare now uses a texture atlas (`Game/assets/ui/flare.png`, made by `Tools/ui/make_flare.py`), like real-life lens flares. It has a starburst on the sun, an anamorphic streak, hexagonal aperture ghosts along the flare axis and a chromatic halo ring.
- **Held items**: the ice axe is held in a proper hammer grip (shaft in the fist, pick down, no twist). The apple rests on the upturned palm instead of sinking into the hand or body. Dropped items lie tilted to the ground surface.
- **Falling and ragdoll**: climbing drains stamina, more so above 110 m. If you run out on a steep face you lose your grip and tumble down as a limp ragdoll. Without an ice axe, ground steeper than 50 degrees makes you slip. Hard impacts, fast slides and long drops cost health ("YOU FELL 46 M"). You get up again after you stop.
- Saves from older versions keep your survivor, stats and items but start at the new map's spawn.

## What's new in 0.4.0

- **Round-planet sky**: the sky is now a physically based atmosphere of spherical shells around a 6371 km Earth (air molecules, haze, and the ozone layer around 10 to 40 km, fading out at the 100 km Karman line). The horizon sits slightly below eye level (horizon dip) and stars fade through the thicker air near it.
- **Layered clouds on curved shells**: fast low puffs at 240 to 560 m that sit on the mountain tops, the volumetric cumulus layer at 1.4 to 2.9 km, a thin altocumulus sheet at about 4.6 km and slow-looking cirrus streaks at about 9 km. All layers bend down to meet the far horizon.
- **Weather**: random rain on some days (35% chance a day, 1 to 3 hours), grey overcast sky, rain streaks, darker wet ground and mud puddles with ripples and sky reflections in flat spots and hollows. The map never floods. Puddles dry over about 3 game hours, with thin steam rising while they dry.
- **Lens flare** from the sun: starburst, ghosts, halo and streak, hidden by hills, the character and thick clouds.
- **Realistic ground**: photo textures for grass, meadow, dirt (DayZ community assets) and rock with anti-tiling and triplanar rock. The long criss-cross shadow lines on the ground at dusk and night are gone.
- **Climbing**: slopes steeper than 38 degrees cannot be walked. Your survivor slides along them with a "TOO STEEP" message. The new **ice axe** (hotbar slot 5) allows climbing up to 72 degrees with a reaching climb pose.
- **Animation fixes**: real motion-capture running (CMU mocap), no more legs sinking into or stretching over steep mountains, no twisted legs, and the exhausted pose now rests the hands on the thighs instead of passing through them.
- **Held items**: tap a hotbar slot to take the item into one or both hands (apple, bottle, can, bandage, ice axe models). EAT / DRINK / USE and DROP buttons appear next to the crosshair. Tap the slot again to put it away. Dropped items lie on the ground and can be picked up with TAKE.
- **Loading screen**: entering the world shows a 25 s loading screen (24 s + 20 ticks) with a spinning circle, NOW LOADING and a percentage, plus 174 two-sentence tips that change every 10 s (9 s + 20 ticks).
- **Frame rate** dropdown in Settings > Graphics: 30, 60 or 120 FPS (120 needs a 120 Hz screen).
- The character switch button was removed from the in-game HUD. Choose your survivor on the character screen.
- Inventory: "DRAG TO ROTATE" no longer overlaps the character's feet. The third-person camera no longer clips into slopes.

## What's new in 0.3.1

- Volumetric clouds replace the flat 2D cloud layer. A raymarched cumulus layer sits 1400 to 2900 m up. It is built from a tileable 64^3 Perlin-Worley / Worley noise texture with a weather map for coverage. Edge erosion makes the bottoms wispy and the tops billowy. Each sample marches toward the sun or moon for self-shadowing (Beer's law plus a multiple-scattering term). A two-lobe Henyey-Greenstein phase gives the silver lining, and the clouds drift with the wind. They render at reduced resolution and are composited in the sky pass, so sun rays still shine through the gaps.
- New Settings > Graphics > VOLUMETRIC CLOUDS option: OFF, LOW (16 steps, 1/3 res) or HIGH (32 steps, 1/2 res). The old gameplay CLOUDS toggle is migrated automatically.
- A real night sky: three layers of round, pixel-stable stars with blue-white to orange colours and subtle twinkle. They rotate around the celestial pole with the time of day. There is also a faint Milky Way band with dust lanes, and a moon with maria.

## What's new in 0.3.0

- **Grass**: instanced, wind-animated grass in 7 height variants (12 cm lawn to 1 m seeded meadow grass with golden tips). It grows in patches, leaves bare spots, stays off rock and snow and bends away from the player. Grass is streamed in 16 m tiles around the player, with full density near you and a smooth fade further out. New settings in Graphics: **Grass quality** (Off / Low / Medium / High / Ultra) and **Grass distance** (30 / 60 / 100 / 150 m).
- **Sun rays**: light shafts from the sun stream past hills, grass blades and the character. They are strongest at sunrise and sunset. Setting: **Sun rays** (Off / Low / High).
- **New HUD** (based on the reference images):
  - Top-right: icon-only buttons (switch character, TPP / FPP, pause) in a row, with a rotating **radar** minimap under them (terrain colours, hillshade, 10 m contour lines, player arrow and a north marker).
  - Bottom-right: **temperature, energy, food, blood, hydration and health** icons, each filled from the bottom by its level (white, then yellow below 40% and red below 20%; temperature turns blue when cold and red when hot). Above them is the stamina bar with a sprint icon, with no text.
  - The joystick is a plain white ring and knob. The hint text and the mood label were removed. The clock stays at the top-left.
- **Hotbar**: 7 item slots plus the **=** slot that opens the inventory. Tap a slot to select it and tap it again to use the item.
- **Inventory**: a transparent overlay with 10 tabs on the left (Backpack is active, the other 9 are locked: "coming soon"). There is a player panel with your character floating in 3D (drag to rotate) and all your stats, an 8 x 4 backpack grid, the hotbar row, item details and a USE button. Tap an item, then tap another slot to move, swap or stack it.
- **Survival**: hydration and food drain over time (faster when running). Energy follows effort. Body temperature follows the environment (cold nights and snowy peaks), and being cold makes the character shiver. Blood regenerates when you are fed. Health drops from dehydration, starvation, hypothermia or blood loss. If it reaches zero you die and can respawn. Items: water bottle, apple, canned beans, bandage. Stats and items are saved.
- **DayZ RTM run animation**: the run now uses the `zmbErcSprint9.rtm` clip from [JebetrexxMC/DayZ-Source](https://github.com/JebetrexxMC/DayZ-Source), retargeted to our skeleton (pelvis, spine and legs; arms stay procedural). Settings > Gameplay > **Run animation** switches between DayZ RTM and the procedural run. Walk and idle stay procedural: that repository only has zombie, dog and melee clips, and the erect zombie sprint is the only one with a human-looking gait (the zombie walks are shuffles).
- **Hand twist fixed**: while running, the hands no longer twist backwards. The thumb target now follows the elbow bend, and the forearm / wrist twist is limited.

## What's new in 0.2.0

- **True fullscreen**: a small Java activity (`Game/java/.../ZumiezActivity.java`) hides the status and navigation bars (immersive sticky, they come back hidden after a swipe) and draws into the notch / camera cutout, so there is no black strip on the left side in landscape.
- **Shadow stays at the feet**: the shadow map now follows the player and adapts to the sun height, and the feet are placed on the real ground with leg IK (each foot is tilted to the slope), so on mountains the shadow touches the shoes.
- **Eyes fixed**: the transparent cornea was showing the black corner of the eye texture. Now the iris, pupil and white are visible, with a wet highlight.
- **Arms fixed**: the "picking" pose is gone; arms hang relaxed with palms toward the thighs.
- **Living idle animations**: breathing, weight shifts and the character looking around on its own (left / right) without input. It reacts to its state with moods shown on the HUD: CALM, CURIOUS, TIRED, EXHAUSTED (hands on knees, heavy breathing after a long run), COLD (arms crossed, shivering on snowy peaks and at night), NERVOUS and PANIC (looking around quickly in the dark).
- **Stamina**: running drains it; when it is empty the character is exhausted and can only walk until it recovers.
- **24-hour time cycle**: the sun and moon move across the sky, with sunrise and sunset colors, stars and the moon at night, moonlight shadows, and a clock on the HUD. Day length is 12, 24, 48 or 96 real minutes.
- **Clouds**: animated procedural clouds lit by the sun (can be turned off).
- **World streaming**: endless terrain streamed in chunks around the player with 5 detail levels. The default streaming distance is 450 m (options 1 km, 2 km, 4.5 km), with a soft haze at the edge so the horizon has no hard cut.
- **Cameras**: the free cam was removed. **TPP/FPP** button switches between the third-person over-the-shoulder camera (right or left shoulder in settings) and first person (eyes in the head, the body is visible when looking down, head bob with idle / walk / run states like the linked HeadBobComponent gist; can be turned off).
- **More detail**: the face and neck get an extra subdivision (about +130,000 vertices per character) and the skin shader adds pores, a second specular lobe and better subsurface light.

## Features

- **Main menu**: PLAY (continues your save, or starts a new game if there is none), NEW GAME, SETTINGS and QUIT. The background is intentionally empty black; a real background is coming later.
- **Character select**: a 3D turntable on black with < > arrows; drag to rotate. It shows the live vertex, triangle and bone counts and the level of detail.
- **Characters**: 4 realistic humans, each with 53 bones (Unreal-mannequin bone names) and three detail levels (Settings > Graphics > Level of detail):

  | Character | Ultra vertices | Ultra triangles | Vertices sculpted | High vertices | Low vertices |
  |---|---|---|---|---|---|
  | Marcus | 319,407 | 623,910 | 301,693 | 171,763 | 22,811 |
  | Aiko | 297,234 | 579,554 | 280,931 | 166,480 | 21,247 |
  | Dante | 291,903 | 568,570 | 278,072 | 156,120 | 20,459 |
  | Elena | 320,098 | 620,378 | 295,743 | 187,340 | 24,647 |

  Ultra is the default. Use High or Low on older or 32-bit phones.
- **World**: procedural terrain only, with no trees or props. It's endless, with a gentle meadow at the spawn point, rolling hills and ridged snowy mountains. Grass, dirt, rock and snow are blended by slope and height.
- **Animation**: procedural human motion. Walk and run strides come from the leg length so the feet don't slide; knees bend in the swing, the heel strikes and the toes push off; the arms swing opposite to the legs and the body leans when running and turning. Feet follow the ground with IK.
- **Controls**:
  - Left joystick: moves relative to the camera (in first person: forward, back and strafe). Push the stick fully to run.
  - Drag on the right side to look around.
  - Top-right icons: TPP / FPP camera, pause (Resume / Settings / Main Menu). The Android back button also works (it closes the inventory).
  - Hotbar: tap a slot to hold the item, use the buttons next to the crosshair, tap the slot again to put it away. **=** opens the inventory.
- **HUD**: clock, icon buttons, radar, hotbar, survival stats and stamina bar (see 0.3.0 above).
- **Settings**:
  - Graphics: resolution scale, level of detail (Low / High / Ultra), shadows, anti-aliasing (FXAA / MSAA 2x / 4x), frame rate dropdown (30 / 60 / 120 FPS), V-sync, world streaming (450 m / 1 km / 2 km / 4.5 km), grass quality, grass distance, sun rays and lens flare, volumetric clouds, brightness, contrast, saturation.
  - Controls: look sensitivity, invert Y, joystick size, left-handed layout.
  - Gameplay: default view (TPP / FPP), TPP shoulder, head bob, field of view, FPS counter, day length, new game start time (morning / noon / evening / night), clouds, run animation (procedural / motion capture).
  - Audio: coming soon.
  - Buttons: SAVE CHANGES, RESET TO DEFAULT, DISCARD CHANGES.

## Repository layout

| Path | What it is |
|---|---|
| `Game/src` | C++17 game: `main.cpp` (app, rendering, screens, HUD, inventory, input), `character.*` (mesh loader, animation, RTM clip playback), `terrain.h`, `grass.h`, `ui.*`, `shaders.h` |
| `Game/assets` | Data packed into the APK: `.zmesh` characters, textures, Oswald font, `ui/icons.png`, `anim/dayz_run.zanim` |
| `Tools/dayz` | `rtm.py` (DayZ / Arma `RTM_0101` reader) and `rtm2zanim.py` (retargets an RTM clip to the game's `.zanim` format) |
| `Tools/ui/make_icons.py` | Builds the HUD icon sheet from Material Symbols |
| `Tools/ui/make_flare.py` | Builds the lens flare texture atlas |
| `Tools/map/make_map.py` | Converts the terrain2stl STL (`terrain-4904.stl`) into the game heightmap `Game/assets/map/terrain.hm` |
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
2. Subdivides the body twice and the clothes and hair once, adds one more subdivision on the face and neck, then runs a sculpt pass that moves every vertex to add skin and cloth micro-detail. That's where the 278,000+ edited vertices per character come from.
3. Writes the game mesh (`.zmesh` Ultra, `_high` and a low-detail `_lod1`), the textures, a rigged `.glb`, a JSON report and a Cycles preview render.

## Notes

- The game uses the Android NDK directly (NativeActivity + OpenGL ES 3) and has no engine dependency. The Unreal Engine source repository could not be accessed from the build environment (GitHub returns 403 because of the EpicGames organization's access rules), and building Unreal for Android isn't practical there. The rigged `.glb` characters in `Assets/Characters` import straight into Unreal Engine or Blender if you want to move to Unreal later.
- Audio isn't implemented yet.

## DayZ RTM notes

The RTM files in DayZ-Source are `RTM_0101` clips: a header, the bone names, then for each frame a phase and a 4x3 model-space matrix per bone. `Tools/dayz/rtm2zanim.py` recovers each joint position from the matrices, removes the root yaw, aligns the cycle so that phase 0 is the left foot forward, averages the 3 cycles of the sprint into 32 samples and writes bone directions relative to the Arma bind pose. The game then maps those onto its own rest pose, scales the stride to the character's leg length and blends the clip in by speed.

```bash
gh api -H "Accept: application/vnd.github.raw" repos/JebetrexxMC/DayZ-Source/contents/Legacy/dayz_anim/zmb/zmbErcSprint9.rtm > zmbErcSprint9.rtm
python3 Tools/dayz/rtm2zanim.py Game/assets/anim/dayz_run.zanim zmbErcSprint9.rtm 3
```

The DayZ Mod animation data belongs to Bohemia Interactive. Its assets are usually released under the Arma Public License Share Alike (non-commercial), and the DayZ-Source repository has no license file, so check the terms before any commercial use.

## Credits

- Human models, clothes, hair and skin: [MakeHuman system assets](https://static.makehumancommunity.org/assets/assetpacks/makehuman_system_assets.html), CC0. Built with [MPFB2](https://github.com/makehumancommunity/mpfb2).
- Font: [Oswald](https://github.com/google/fonts/tree/main/ofl/oswald), SIL Open Font License (`Game/assets/fonts/OFL.txt`).
- [stb_image, stb_truetype, stb_image_write](https://github.com/nothings/stb), public domain / MIT.
- Android `native_app_glue`, from the Android NDK (Apache 2.0).
- HUD icons: [Material Symbols](https://github.com/google/material-design-icons), Apache 2.0.
- Run animation: [CMU Graphics Lab Motion Capture Database](http://mocap.cs.cmu.edu/), subject 35 trial 22 (BVH via [una-dinosauria/cmu-mocap](https://github.com/una-dinosauria/cmu-mocap)), retargeted with `Tools/mocap`.
- Rocks: [Poly Haven](https://polyhaven.com) CC0 scans boulder_01, rock_07 and rock_09 (rebuilt with `Tools/rocks`). Ground textures: Poly Haven CC0 sparse_grass, forrest_ground_01, forest_ground_04 and rock_face (`Tools/terrain`).
- Post effects: [X-PostProcessing-Library](https://github.com/JebetrexxMC/X-PostProcessing-Library) (MIT, Copyright (c) 2020 QianMo) and [CorgiFX](https://github.com/JebetrexxMC/CorgiFX) (CC0, fog noise texture in `assets/fx`).
- Moon: [NASA SVS CGI Moon Kit](https://svs.gsfc.nasa.gov/4720) LROC colour map (public domain).
- Trees, stump, log and bark: [Poly Haven](https://polyhaven.com) CC0 assets fir_tree_01, pine_tree_01, island_tree_02, tree_stump_01, dead_tree_trunk and jolcham_oak_bark_01 (rebuilt with `Tools/trees`).
- Ground textures: grass, meadow and rock from [ambientCG](https://ambientcg.com/) (CC0); dirt from the DayZ community assets in [JebetrexxMC/DayZ-Source](https://github.com/JebetrexxMC/DayZ-Source).
