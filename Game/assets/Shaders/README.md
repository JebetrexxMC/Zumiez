# Zumiez Shaders (.fx)

Every `.fx` file in this folder is a post-processing effect that the game loads at runtime (the "FX build", 0.12.8).
They are GLSL ES 3.0 ports of well-known ReShade effects: ReShade's own HLSL/FX language and Microsoft's FX11
(Direct3D 11 Effects) cannot run on Android OpenGL ES, so each effect is rewritten in GLSL with the same uniform
names as the ReShade original. That way a normal ReShade preset `.ini` sets the values directly.

## File format

```glsl
// Name.fx - credits / licence
#technique Vibrance          // the ReShade technique name used in ReShadePreset.ini
#pragma mips                 // optional: the effect reads blurred mip levels with texLod(uv, lod)
uniform float Vibrance = 0.15;                     // defaults allowed, same names as ReShade
uniform vec3 VibranceRGBBalance = vec3(1.0);
vec3 fx(vec3 c, vec2 uv) { ... }   // per-pixel effect (gets the colour), or
vec3 fx(vec2 uv) { ... }           // neighbourhood effect (reads the image with tex / texOff / texLod)
```

Helpers: `tex(uv)`, `texOff(uv, pixels)`, `texLod(uv, lod)`, `luma(c)`, `hash12(p)`, `rgb2hsv`, `hsv2rgb`, `uTexel`,
`uTime`, `BUFFER_RCP_WIDTH`, `BUFFER_RCP_HEIGHT`, `BUFFER_SCREEN_SIZE`, `saturate`, `lerp`, `frac`.

`index.txt` lists the files that are loaded. To add an effect, drop a new `.fx` here and add its name to `index.txt`.

## Presets

`Presets/*.ini` are ReShade preset files (`Techniques=Name@File.fx,...` plus `[File.fx]` sections):

- `Zumiez.ini`: the default, light (LumaSharpen, Vibrance, Levels, Tonemap, Clarity), 2 GPU passes
- `OnceHuman.ini`: the uploaded "Once Human Reshade" preset (Witch-OnceHuman.ini), 12 effects in 5 passes
- `ImprovedVisual.ini`: the uploaded "Reshade improved visual" preset, 5 effects in 3 passes

Pick one in Settings > Graphics > SHADER FX PRESET (.FX) and set SHADER FX STRENGTH. Techniques without a port
(for example SMAA, which the game's own anti-aliasing setting covers) are skipped.

## Speed

Post effects always cost some GPU time: they run after the 3D frame. Consecutive per-pixel effects are fused into one
pass to keep it low, and the chain switches off with the PERFORMANCE preset and when adaptive performance is at its
lowest level. Frame rate comes mostly from render resolution, grass density / distance, shadows and view distance.
