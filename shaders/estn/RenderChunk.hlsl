// Part of OldFeel (GPL-3.0). Port of ESTN Shaders, Copyright (C) 2020 FlameRender Studios (Eldeston),
// GPL-3.0: https://github.com/Eldeston/ESTN-Shaders. Modified for RenderDragon by OldFeel.
// ESTN Shaders terrain, ported to RenderDragon (RenderChunk.material.bin).
// Base behaviour is the game's own shader, transcribed from its bytecode for every variant
// (texture / light-map unpacking, fog, tint mask, alpha test, dithered fade, seasons, depth-only),
// with ESTN's effects layered on top: waving plants, water waves, sharper torch light, block-face
// shadows, emissive glow, water noise, tone mapping, grey rain, atmospheric fog, sun beams, ESTN fog
// colours. Positions are computed identically ('precise') in every pass, so the depth pre-pass and
// the colour pass agree even with waving plants.
#include "estn_common.hlsli"

// ---- ESTN settings (preset dashboard defaults) ----
#define PLANT_WAVES 1
#define WATER_WAVES 1
#define WATER_NOISE 1
#define LAYERED_NOISE 1
#define BASIC_SHADOWS 1
#define NORM_SHADOWS 1
#define EXTRA_SHADOWS 1
#define EMISSIVE_MAPS 1
#define HDR 1
#define ATMO 1
#define SHADOW_FOG 1
#define BEAMS 1
#define PLANT_WAVE_SCALE 2.0     // the old engine moved plants in screen space; here it's blocks
#define WATER_WAVE_SCALE 1.0
#define LIGHT_SWAP 0             // 1 if block light / sky light come out swapped in game

#define LIGHT_COL float3(0.15, 0.1, 0.05)
#define SHADOW_COL float3(0.0, 0.0, 0.64)
#define SHADOW_B 0.42
#define SHD_ALPHA 0.64
#define LIGHT_SHRP 3.0
#define LIGHT_SIZE 1.25
#define EMISS_VALUE 1.64
#define MAX_HEIGHT 64.0
#define MIN_HEIGHT 32.0
#define DENSITY_MAX 1.3
#define DENSITY_MIN 1.2
#define DENSITY_RAIN 2.0
#define AD_COLOR float4(0.6, 0.8, 1.2, 1.0)
#define AN_COLOR float4(0.16, 0.24, 0.32, 1.0)
#define AS_COLOR float4(0.6, 0.5, 0.7, 1.0)
#define PI 3.14159265

#if defined(PASS_AlphaTest) || defined(PASS_DepthOnlyAlphaTest)
#define ALPHA_TESTED 1
#endif
#if defined(PASS_DepthOnlyOpaque) || defined(PASS_DepthOnlyAlphaTest)
#define DEPTH_ONLY 1
#endif
#if defined(FLAG_Dithering_On) && (defined(PASS_AlphaTest) || defined(PASS_Transparent))
#define DITHER 1
#endif
#if defined(FLAG_Seasons_On) && (defined(PASS_Opaque) || defined(PASS_AlphaTest))
#define SEASONS 1
#endif

// ---------------------------------------------------------------- vertex
#ifdef VERTEX
cbuffer VertexUniforms : register(b0) {
    float4 u_proj[4];
    float4 u_view[4];
#ifndef INSTANCING
    float4 u_model[16];
#endif
    float4 FogAndDistanceControl;   // x fog start, y fog end, z render distance
    float4 FogColor;
    float4 MeshContext;
    float4 RenderChunkFogAlpha;
    float4 SubPixelOffset;
    float4 ViewPositionAndTime;     // xyz camera, w time
};
#endif

struct VSIn {
    float4 color0 : COLOR0;
    float3 position : POSITION;
    float2 texcoord0 : TEXCOORD0;
    float2 lightmapIn : TEXCOORD1;
#ifdef INSTANCING
    float4 i0 : TEXCOORD7;
    float4 i1 : TEXCOORD6;
    float4 i2 : TEXCOORD5;
#endif
};

struct V2F {
    float4 position : SV_POSITION;
    float4 clipPosition : COLOR1;
    float4 color0 : COLOR0;
    float2 maskFlags : TEXCOORD2;
    float2 lightmapUV : TEXCOORD1;
    float4 fog : COLOR2;              // rgb fog colour, a fog amount
    centroid float2 uv : TEXCOORD0;
    float3 worldPos : TEXCOORD3;
    float4 worldPosition : COLOR3;
    float4 local : TEXCOORD4;         // chunk-local position, w = time
    float4 fogVals : TEXCOORD5;       // ESTN [shadow fog, beam fog, atmosphere fog], w = original vertex alpha
    float4 screenPos : TEXCOORD6;     // xyz screen position (ESTN), w = rain amount
    float4 rel : TEXCOORD7;           // camera-relative position, w = render distance
};

bool isBlock(float4 col) { return rgb2hsv(col).y == 0.0; }
bool isPlant(float4 col) { float h = rgb2hsv(col).x; return h >= 0.15 && h <= 0.4; }

#ifdef VERTEX
V2F main(VSIn i) {
    V2F o;
    // ---- unpack like the game does
    uint2 l = (uint2)round(i.lightmapIn * 65535.0);
    o.maskFlags = float2((l.x & 256u) != 0 ? 1.0 : 0.0, (l.y & 256u) != 0 ? 1.0 : 0.0);
    o.lightmapUV = float2((l.y >> 4) & 15u, l.y & 15u) * (1.0 / 15.0);
    uint2 t = (uint2)round(i.texcoord0 * 65535.0);
    o.uv = float2((t & 0x7FFFu) << 1) * (1.0 / 65536.0) + (float2((t >> 15) & 1u) * 2.0 - 1.0) * (1.0 / 32768.0);
    float2 uv1 = LIGHT_SWAP ? o.lightmapUV.yx : o.lightmapUV;   // x block light, y sky light

    precise float4 p = float4(i.position, 1.0);
#ifdef INSTANCING
    precise float3 world = float3(dot(p, i.i0), dot(p, i.i1), dot(p, i.i2));
#else
    precise float3 world = (p.x * u_model[0] + p.y * u_model[1] + p.z * u_model[2] + u_model[3]).xyz;
#endif
    float time = ViewPositionAndTime.w;
    float3 rel = world - ViewPositionAndTime.xyz;
    float cameraDepth = length(rel);
    float3 tiledPos = fmod(frac(i.position / 16.0) * PI, PI);

    // ---- ESTN waves (same in every pass, so depth and colour passes match)
#if PLANT_WAVES && defined(ALPHA_TESTED)
    {
        float wind = cos(dot(float3(tiledPos.xz, time), float3(1.0, 1.0, 1.6))) * 0.75 * uv1.y;
        if (isPlant(i.color0) && !isBlock(i.color0))
            world.x += (sin(dot(float4(tiledPos, time), float4(6.0, -6.0, 6.0, 3.0))) * 0.025 + lerp(0.014, -0.028, wind)) * PLANT_WAVE_SCALE;
    }
#endif
#if WATER_WAVES && defined(PASS_Transparent)
    {
        float waveFar = smoothstep(36.0, 24.0, cameraDepth);
        if (i.color0.a < 0.95 && !isBlock(i.color0))
            world.y += cos(dot(float4(tiledPos, time), float4(4.0, 4.0, 4.0, 3.0))) * 0.064 * waveFar * WATER_WAVE_SCALE;
    }
#endif

    // ---- position, as the game does it (with its sub-pixel offset)
    precise float4 view = world.x * u_view[0] + world.y * u_view[1] + world.z * u_view[2] + u_view[3];
    float4 cx = float4(u_proj[0].x, u_proj[1].x, u_proj[2].x + SubPixelOffset.x, u_proj[3].x);
    float4 cy = float4(u_proj[0].y, u_proj[1].y, u_proj[2].y - SubPixelOffset.y, u_proj[3].y);
    float4 cz = float4(u_proj[0].z, u_proj[1].z, u_proj[2].z, u_proj[3].z);
    float4 cw = float4(u_proj[0].w, u_proj[1].w, u_proj[2].w, u_proj[3].w);
    precise float4 clip = float4(dot(cx, view), dot(cy, view), dot(cz, view), dot(cw, view));
    o.position = clip;
    o.clipPosition = clip;
    o.worldPos = world;
    o.worldPosition = float4(world, 0.0);
    o.local = float4(i.position, time);
    o.screenPos = float4(clip.xyz / (clip.z + 1.0), 0.0);

    // ---- the game's fog amount
    float3 fc = MeshContext.x > 0.5 ? float3(0.99, 1.0, 100000.0) : FogAndDistanceControl.xyz;
    float fogA = saturate((length(ViewPositionAndTime.xyz - world) / fc.z + RenderChunkFogAlpha.x - fc.x) / (fc.y - fc.x));

    // ---- ESTN: time of day from the fog colour, rain from the fog distance
    float dayA = pow(saturate(1.0 - FogColor.b * 1.2), 0.5);
    float nightA = pow(saturate(1.0 - FogColor.r * 1.5), 1.2);
    float rainA = saturate(pow(max((0.7 - FogAndDistanceControl.x) / max(FogAndDistanceControl.y - FogAndDistanceControl.x, 1e-3), 0.0), 3.0));
    bool underwater = FogAndDistanceControl.x < 0.05;
    float renderDist = max(FogAndDistanceControl.z, 1.0);

    float heightFog = lerp(MAX_HEIGHT, MIN_HEIGHT, rainA);
    float nightFog = lerp(DENSITY_MAX, DENSITY_MIN, nightA) * ((1.0 - rainA) + rainA * DENSITY_RAIN);
    float height1 = rel.y < 0.0 ? -(rel.y / heightFog) * abs(rel.y / heightFog) : 0.0;
    float height2 = rel.y < 0.0 ? -(rel.y / 45.0) * abs(rel.y / 45.0) : 0.0;
    float fog1 = cameraDepth / (renderDist / nightFog);
    float fog2 = cameraDepth / heightFog;
    float fog3 = cameraDepth / 24.0;
    o.fogVals.z = clamp(lerp(fog1 * fog1, sqrt(fog2), height1), 0.0, 0.7);
    o.fogVals.y = clamp(lerp(fog3, sqrt(fog2), height2), 0.0, 0.64) * dayA * pow(1.0 - nightA, 4.0);
    o.fogVals.x = SHADOW_FOG ? saturate(lerp(fog1 * fog1, sqrt(fog2), height1)) * lerp(1.0, 0.64, nightA) : 0.0;
    o.fogVals.w = i.color0.a;

    float3 fogCol = lerp(lerp(lerp(FD_COLOR, FS_COLOR, dayA), FN_COLOR, nightA), FogColor, rainA).rgb;
    o.fog = float4(underwater ? FogColor.rgb : fogCol, fogA);

    o.screenPos.w = rainA;
    o.rel = float4(rel, renderDist);
    o.color0 = i.color0;
#ifdef PASS_Transparent
    if (i.color0.a < 0.95) o.color0.a = lerp(i.color0.a, 1.0, saturate(cameraDepth / renderDist));   // water turns opaque far away
#endif
    return o;
}
#endif

// ---------------------------------------------------------------- fragment
#ifdef FRAGMENT
#if defined(PASS_DepthOnlyAlphaTest)
Texture2D s_MatTexture : register(t1);
SamplerState s_MatSampler : register(s1);
#elif !defined(DEPTH_ONLY)
cbuffer FragmentUniforms : register(b1) {
#ifdef DITHER
    float4 u_view[4];
    float4 DitherParams2[3];
    float4 DitherParams;
#endif
    float4 FogColor;
#ifdef DITHER
    float4 ViewPositionAndTime;
#endif
};
Texture2D s_LightMapTexture : register(t0);
SamplerState s_LightMapSampler : register(s0);
Texture2D s_MatTexture : register(t1);
SamplerState s_MatSampler : register(s1);
#ifdef SEASONS
Texture2D s_SeasonsTexture : register(t2);
SamplerState s_SeasonsSampler : register(s2);
#endif
#endif

float maxC(float3 x) { return max(x.r, max(x.g, x.b)); }
float4 hsv2rgb(float4 c) {
    float4 K = float4(1.0, 2.0 / 3.0, 1.0 / 3.0, 3.0);
    float3 p = abs(frac(c.xxx + K.xyz) * 6.0 - K.www);
    return float4(c.z * lerp(K.xxx, saturate(p - K.xxx), c.y), c.a);
}
float hash11(float p) { float p1 = frac(p * 0.1031); p1 *= p1 + 33.33; return frac(p1 * p1 * 2.0); }
float vnoise1(float p) { float i = floor(p), f = frac(p); return lerp(hash11(i), hash11(i + 1.0), f * f * f * (f * (f * 6.0 - 15.0) + 10.0)); }
float2 rand22(float2 n) { return frac(sin(float2(dot(n, float2(12.9898, 4.1414)), dot(n, float2(78.233, 314.13)))) * 10000.0); }
float vnoise2(float2 p, float time, float tiles) {
    p = p * tiles + time;
    float2 i = floor(p), f = frac(p);
    float2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return lerp(lerp(rand12(fmod(i, tiles)), rand12(fmod(i + float2(1, 0), tiles)), u.x),
                lerp(rand12(fmod(i + float2(0, 1), tiles)), rand12(fmod(i + 1.0, tiles)), u.x), u.y);
}
float voronoi2D(float2 uv, float time, float tiles) {
    uv *= tiles; float dist = 1.0;
    [unroll] for (int x = 0; x <= 1; x++)
        [unroll] for (int y = 0; y <= 1; y++) {
            float2 p = floor(uv) + float2(x, y);
            float d = length(0.27 * sin(rand22(fmod(p, tiles)) * 12.0 + time) + float2(x, y) - frac(uv));
            dist = min(d, dist);
        }
    return dist;
}

#ifdef DITHER
// the game's near-camera dithered fade, transcribed
bool ditherCut(V2F i) {
    float3 fwd = normalize(float3(u_view[0].z, u_view[1].z, u_view[2].z));
    float d = dot(-fwd, i.worldPosition.xyz - ViewPositionAndTime.xyz);
    float t = saturate((d - DitherParams2[2].x) / (DitherParams2[2].y - DitherParams2[2].x));
    t = t * t * (3.0 - 2.0 * t);
    float2 sp = (i.clipPosition.xy / i.clipPosition.w) * 0.5 + 0.5;
    sp = floor(sp * DitherParams.xy / DitherParams2[2].z) * DitherParams2[2].z;
    float4 q = floor(sp.xyxy * float4(0.25, 0.25, 0.5, 0.5));
    float2 qa = frac(q.xz * 0.5 + q.yw * q.yw * 0.75);
    float b = qa.x * 0.25 + qa.y;
    float2 s = floor(sp);
    float c = frac(s.x * 0.5 + s.y * s.y * 0.75);
    float threshold = ((b * 0.25 + c) * 64.0 + 0.5) * 0.015625;
    return threshold >= t;
}
#endif

float4 main(V2F i) : SV_TARGET {
#if defined(PASS_DepthOnlyOpaque)
    return float4(0, 0, 0, 0);
#elif defined(PASS_DepthOnlyAlphaTest)
    if (s_MatTexture.Sample(s_MatSampler, i.uv).a < 0.5) discard;
    return float4(0, 0, 0, 0);
#else
    float4 diffuse = s_MatTexture.Sample(s_MatSampler, i.uv);
#ifdef DITHER
    bool cut = ditherCut(i) && i.maskFlags.x > 0.5;
#endif
#ifdef PASS_AlphaTest
#ifdef DITHER
    if (cut || diffuse.a < 0.5) discard;
#else
    if (diffuse.a < 0.5) discard;
#endif
#endif
    float time = i.local.w;
    float2 uv1 = LIGHT_SWAP ? i.lightmapUV.yx : i.lightmapUV;
    float3 N = normalize(cross(normalize(ddx(i.local.xyz)), normalize(ddy(i.local.xyz))));
    float dayA = pow(saturate(1.0 - FogColor.b * 1.2), 0.5);
    float nightA = pow(saturate(1.0 - FogColor.r * 1.5), 1.2);
    float rainA = i.screenPos.w;
    float2 lmSky = LIGHT_SWAP ? float2(1, 0) : float2(0, 1);
    float terrainTime = pow(maxC(s_LightMapTexture.Sample(s_LightMapSampler, lmSky).rgb), 5.0);
    float terraDim0 = maxC(s_LightMapTexture.Sample(s_LightMapSampler, lmSky).rgb);
    float terraDim1 = maxC(s_LightMapTexture.Sample(s_LightMapSampler, float2(0, 0)).rgb);
    bool dimension = terraDim0 == terraDim1;            // Nether / End: no sky light change
    float shdMap = maxC(s_LightMapTexture.Sample(s_LightMapSampler, LIGHT_SWAP ? float2(uv1.y, 0) : float2(0, uv1.y)).rgb);
    float2 uv2 = saturate(pow(uv1, float2(LIGHT_SHRP, 1.0)) * float2(LIGHT_SIZE, 1.0));

    // ---- base colour: the game's tint logic, with ESTN's vertex-colour treatment
    float4 inColor = i.color0;
    float4 albedo;
#ifdef SEASONS
    float3 season = s_SeasonsTexture.Sample(s_SeasonsSampler, inColor.xy).rgb * 2.0 - 1.0;
    albedo = float4(diffuse.rgb * (inColor.z * season + 1.0) * inColor.w, 1.0);
    bool blockCol = false;
#else
    bool blockCol = isBlock(inColor);
    float4 hsvCol = rgb2hsv(inColor);
    float colAmb = normalize(float2(hsvCol.z, 0.56)).x;
    float3 tint = blockCol ? sqrt(inColor.rgb) : hsv2rgb(float4(hsvCol.xy, colAmb, 1.0)).rgb;
#if defined(PASS_AlphaTest)
    albedo = float4(diffuse.rgb * tint, diffuse.a);
#else
    if (i.maskFlags.y > 0.5)      // tint mask (e.g. grass block sides)
        albedo = float4(lerp(diffuse.rgb, diffuse.rgb * tint, diffuse.a) * inColor.a, 1.0);
    else
#ifdef PASS_Transparent
        albedo = float4(diffuse.rgb * tint, diffuse.a * inColor.a);
#else
        albedo = float4(diffuse.rgb * tint, inColor.a);
#endif
#endif
#endif

    // ---- ESTN lighting: sharper torch light, emissive glow
    float emissive = smoothstep(0.864, 1.0, saturate(lerp(0.45, maxC(diffuse.rgb), 2.5))) * maxC(diffuse.rgb);
    float2 lmUV = LIGHT_SWAP ? uv2.yx : uv2;
    albedo.rgb *= s_LightMapTexture.Sample(s_LightMapSampler, lmUV).rgb;
#if EMISSIVE_MAPS
    if (blockCol)
        albedo.rgb *= lerp(1.0, EMISS_VALUE * lerp(0.4, 1.0, emissive),
                           smoothstep(0.8564, 0.8745, uv1.x) * lerp(1.0 - pow(shdMap, 5.0), lerp(1.0, 0.4, uv1.y), rainA));
#endif

    // ---- ESTN shadows: faces turned from the light, ambient occlusion, low sky light
    float3 shadowAmbient = SHADOW_COL * SHADOW_B * lerp(albedo.rgb, float3(1, 1, 1), i.fogVals.x);
    float shdX = 0.0, shdY = 0.0;
#if NORM_SHADOWS
    shdX = max(N.y, N.z) < 0.5 && !(saturate(abs(N.z)) > 0.75) ? 0.0 : 1.0;
#endif
#if EXTRA_SHADOWS
    if (blockCol) shdX = 1.0 - (maxC(inColor.rgb) - 0.64) * 31.0;
#endif
#if BASIC_SHADOWS
    shdY = 1.0 - (uv1.y - 0.867) * 124.0;
#endif
    float shadowV = saturate(max(shdX, shdY)) * SHD_ALPHA;
#if SHADOW_FOG
    shadowV = saturate(lerp(shadowV, shadowV * 1.4, i.fogVals.x));
#endif
    albedo.rgb = lerp(albedo.rgb, shadowAmbient, shadowV * (1.0 - uv2.x) * pow(lerp(1.0, SHD_ALPHA, max(dayA, rainA)), 1.4));

    // ---- ESTN water noise (water only)
#if WATER_NOISE && defined(PASS_Transparent)
    if (i.fogVals.w < 0.95 && i.fogVals.w != 0.0 && !blockCol) {
        float2 wp = frac(i.local.xz / 16.0);
        float waterNoi = voronoi2D(wp, time * 0.27, 3.0);
#if LAYERED_NOISE
        waterNoi += vnoise2(wp, time * 0.2, 45.0) * 0.15;
#endif
        float n4 = waterNoi * waterNoi * waterNoi * waterNoi;
        albedo.rgb *= saturate((n4 * 1.2 + 0.36) * (1.0 - i.fogVals.z) + i.fogVals.z);
    }
#endif

    // ---- ESTN torch tint, tone map, grey rain, HDR
    albedo.rgb = lerp(albedo.rgb + LIGHT_COL * uv2.x, albedo.rgb, lerp(shdMap, 0.5, rainA));
    albedo.rgb = toneA(albedo.rgb);
#if HDR
    albedo = rgb2hdr(albedo);
#endif

    // ---- ESTN atmospheric fog and sun beams
#if ATMO
    float3 atmoCol = dimension ? FogColor.rgb * 2.0
        : lerp(lerp(lerp(AD_COLOR, AS_COLOR, dayA), AN_COLOR, nightA), lerp(float4(0.24, 0.24, 0.24, 0.24), FogColor, maxC(FogColor.rgb)), rainA).rgb;
    albedo.rgb = lerp(albedo.rgb, atmoCol, i.fogVals.z);
#endif
#if BEAMS
    if (!dimension) {
        float3 rp = i.rel.xyz;
        float beamFar = saturate(abs(rp.x) / (i.rel.w / 1.6));
        float sunBeam = pow(vnoise1(atan2(rp.y, rp.z) / (PI * 2.0) * 75.1), 1.75) * 1.75;
        float2 sp = i.screenPos.xy;
        sunBeam = smoothstep(1.0, 0.2, length(sp * sp * sp))
                * lerp(saturate(sunBeam) * smoothstep(0.2, 1.0, length(rp.yz) / 16.0), 1.0, saturate(beamFar * beamFar * beamFar));
        albedo.rgb = lerp(albedo.rgb, aSaturation(FogColor.rgb * 1.6, 1.2) * sunBeam, saturate(i.fogVals.y * uv1.y));
    }
#endif

    // ---- final fog (ESTN colours, the game's amount)
    albedo.rgb = lerp(albedo.rgb, dimension ? FogColor.rgb : i.fog.rgb, i.fog.a);

#if defined(PASS_Transparent) && defined(DITHER)
    if (cut) albedo.a = 0.0;
#endif
    return albedo;
#endif
}
#endif
