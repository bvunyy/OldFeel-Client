// Part of OldFeel (GPL-3.0). Port of ESTN Shaders, Copyright (C) 2020 FlameRender Studios (Eldeston),
// GPL-3.0: https://github.com/Eldeston/ESTN-Shaders. Modified for RenderDragon by OldFeel.
// Shared ESTN helpers and settings (from ESTN's functionLib.fxh / presetDefinitions.fr).
#ifndef ESTN_COMMON
#define ESTN_COMMON

// ---- settings (ESTN preset dashboard defaults) ----
#define D_COLOR  float4(0.21, 0.7, 1.0, 1.0)     // day sky
#define N_COLOR  float4(0.0, 0.1, 0.2, 1.0)      // night sky
#define S_COLOR  float4(0.375, 0.125, 0.75, 1.0) // sunset / sunrise sky

#define CD_COLOR float4(1.0, 1.2, 1.2, 1.0)      // day clouds
#define CN_COLOR float4(0.0, 0.15, 0.3, 1.0)     // night clouds
#define CS_COLOR float4(0.75, 0.5, 1.0, 1.0)     // sunset clouds

#define SD_COLOR float4(0.4, 0.6, 0.8, 1.0)      // day sun
#define SN_COLOR float4(0.3, 0.3, 0.6, 1.0)      // night sun
#define SS_COLOR float4(1.0, 0.6, 0.0, 1.0)      // sunset sun

#define FD_COLOR float4(0.2, 0.69, 1.0, 1.0)     // day terrain fog
#define FN_COLOR float4(0.0, 0.1, 0.2, 1.0)      // night terrain fog
#define FS_COLOR float4(0.8, 0.4, 0.1, 1.0)      // sunset terrain fog

#define SATURATION 1.3
#define BRIGHTNESS 1.2
#define EXPOSURE   1.0
#define CONTRAST   1.08
#define MONO_SAT   0.6
#define MONO_B     0.56
#define SV 1.36
#define HV 1.0

// ---- helpers ----
#define MIX2(x, y, z, w) ((w) < 0.5 ? lerp(x, y, saturate((w) / 0.5)) : lerp(y, z, saturate(((w) - 0.5) / 0.5)))

float4 rgb2hsv(float4 c) {
    float4 K = float4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
    float4 p = c.g < c.b ? float4(c.bg, K.wz) : float4(c.gb, K.xy);
    float4 q = c.r < p.x ? float4(p.xyw, c.r) : float4(c.r, p.yzx);
    float d = q.x - min(q.w, q.y);
    float e = 1e-10;
    return float4(abs(q.z + (q.w - q.y) / (6.0 * d + e)), d / (q.x + e), q.x, c.a);
}

float3 aSaturation(float3 col, float a) { return dot(col, float3(0.2125, 0.7154, 0.0721)) * (1.0 - a) + col * a; }
float3 aExposure(float3 col, float a)   { return saturate(col + (a - 1.0)); }
float3 aContrast(float3 col, float a)   { return saturate(0.5 * (1.0 - a) + col * a); }
float3 toneA(float3 c) { return aExposure(aContrast(aSaturation(c, SATURATION), CONTRAST), EXPOSURE) * BRIGHTNESS; }
float4 rgb2hdr(float4 c) { return float4(c.rgb * SV * (1.0 - c.rgb) + c.rgb * HV * c.rgb, c.a); }

// The old engine handed ESTN a rain value (FOG_CONTROL); RenderDragon's sky shader gets none, so
// rain is read from how grey the game's sky colour is (rain desaturates it).
float estnRainFromSky(float4 sky) {
    float4 hsv = rgb2hsv(sky);
    return saturate((0.35 - hsv.y) / 0.25) * step(0.05, hsv.z);
}

float rand12(float2 n) { return frac(sin(dot(n, float2(12.9898, 4.1414))) * 10000.0); }
#endif
