// FilmicPass.fx - Zumiez GLSL ES port of FilmicPass from SweetFX / ReShade (Filmic pass by Ioxa and CeeJay.dk), MIT.
// Film-like tone curve per channel, bleach bypass and fade.
#technique FilmicPass
uniform float Strength = 0.85;
uniform float Fade = 0.4;
uniform float Contrast = 1.0;
uniform float Linearization = 0.5;
uniform float Bleach = 0.0;
uniform float Saturation = -0.15;
uniform float RedCurve = 1.0;
uniform float GreenCurve = 1.0;
uniform float BlueCurve = 1.0;
uniform float BaseCurve = 1.5;
uniform float BaseGamma = 1.0;
uniform float EffectGamma = 0.65;
uniform float EffectGammaR = 1.0;
uniform float EffectGammaG = 1.0;
uniform float EffectGammaB = 1.0;
uniform vec3 LumCoeff = vec3(0.212656, 0.715158, 0.072186);
float sigm(float x, float k) { float y = 1.0 / (1.0 + exp(k / 2.0)); return (1.0 / (1.0 + exp(-k * (x - 0.5))) - y) / (1.0 - 2.0 * y); }
float overlayCh(float d, float b) { return d < 0.5 ? (2.0 * d - 1.0) * (b - b * b) + b : (2.0 * d - 1.0) * (sqrt(b) - b) + b; }
vec3 fx(vec3 c, vec2 uv) {
    vec3 B = clamp(c, 0.0, 1.0);
    B = pow(max(B, 1e-5), vec3(Linearization));
    B = mix(vec3(0.01), B, Contrast);
    float A = dot(B, LumCoeff);
    vec3 D = vec3(A);
    B = pow(max(B, 1e-5), vec3(1.0 / BaseGamma));
    D.r = sigm(D.r, RedCurve); D.g = sigm(D.g, GreenCurve); D.b = sigm(D.b, BlueCurve);
    D = pow(max(D, 1e-5), vec3(1.0 / EffectGamma));
    D = mix(D, 1.0 - D, Bleach);
    D.r = pow(abs(D.r), 1.0 / EffectGammaR); D.g = pow(abs(D.g), 1.0 / EffectGammaG); D.b = pow(abs(D.b), 1.0 / EffectGammaB);
    vec3 C = vec3(overlayCh(D.r, B.r), overlayCh(D.g, B.g), overlayCh(D.b, B.b));
    vec3 F = mix(B, C, Strength);
    F = vec3(sigm(F.r, BaseCurve), sigm(F.g, BaseCurve), sigm(F.b, BaseCurve));
    vec3 iF = F;
    F.r = iF.r * (1.0 - Saturation) + iF.g * Saturation + iF.b * Saturation;
    F.g = iF.r * Saturation + iF.g * ((1.0 - Fade) - Saturation) + iF.b * (Fade + Saturation);
    F.b = iF.r * Saturation + iF.g * (Fade + Saturation) + iF.b * ((1.0 - Fade) - Saturation);
    float N = dot(F, LumCoeff);
    vec3 Cn = N < 0.5 ? (2.0 * N - 1.0) * (F - F * F) + F : (2.0 * N - 1.0) * (sqrt(max(F, 0.0)) - F) + F;
    Cn = pow(max(Cn, 1e-5), vec3(1.0 / Linearization));
    return mix(B, Cn, Strength);
}
