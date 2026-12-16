// Part of OldFeel (GPL-3.0). Port of ESTN Shaders, Copyright (C) 2020 FlameRender Studios (Eldeston),
// GPL-3.0: https://github.com/Eldeston/ESTN-Shaders. Modified for RenderDragon by OldFeel.
// ESTN custom sun / moon (CSUN), ported to RenderDragon (SunMoon.material.bin).
// The quad is enlarged 12x in its model plane (xz) like ESTN does, and the sun is drawn
// procedurally with a glow. Day / night: RenderDragon gives this shader no fog colour, so the moon
// is recognised by its texture's average colour (grey) and sunset by how low the sun is.
#include "estn_common.hlsli"

#define SUN_SIZE  0.018   // ESTN sizeSun / 1000
#define MOON_SIZE 0.030   // ESTN sizeMoon / 1000
#define SUN_POW   3
#define QUAD_HALF 0.0533  // the old engine's sun quad half size in ESTN's units (glow ends at 0.64 = 12x)

cbuffer VertexUniforms : register(b0) {
    float4 u_viewProj[4];
#ifndef INSTANCING
    float4 u_model[16];
#endif
};

cbuffer FragmentUniforms : register(b1) {
    float4 SunMoonColor;
};
Texture2D s_SunMoonTexture : register(t0);
SamplerState s_SunMoonSampler : register(s0);

struct VSIn {
    float4 color0 : COLOR0;
    float3 position : POSITION;
    float2 texcoord0 : TEXCOORD0;
#ifdef INSTANCING
    float4 i0 : TEXCOORD7;
    float4 i1 : TEXCOORD6;
    float4 i2 : TEXCOORD5;
#endif
};

struct V2F {
    float4 position : SV_POSITION;
    float4 color0 : COLOR0;      // x, y = position on the quad (old-engine units), z = sunset amount
    float2 texcoord0 : TEXCOORD0;
    float3 worldPos : TEXCOORD3;
};

#ifdef VERTEX
float3 toWorld(VSIn i, float3 p) {
#ifdef INSTANCING
    float4 q = float4(p, 1.0);
    return float3(dot(q, i.i0), dot(q, i.i1), dot(q, i.i2));
#else
    return (p.x * u_model[0] + p.y * u_model[1] + p.z * u_model[2] + u_model[3]).xyz;
#endif
}

V2F main(VSIn i) {
    V2F o;
    float3 big = float3(i.position.x * 12.0, i.position.y, i.position.z * 12.0);
    float3 world = toWorld(i, big);
    float3 centre = toWorld(i, float3(0.0, i.position.y, 0.0));
    o.position = world.x * u_viewProj[0] + world.y * u_viewProj[1] + world.z * u_viewProj[2] + u_viewProj[3];
    o.worldPos = world;
    o.texcoord0 = i.texcoord0;
    float2 q = sign(i.position.xz) * 12.0 * QUAD_HALF;          // corners of the enlarged quad
    float elevation = normalize(centre).y;
    o.color0 = float4(q, 1.0 - saturate(elevation / 0.35), 1.0);
    return o;
}
#endif

#ifdef FRAGMENT
float4 main(V2F i) : SV_TARGET {
    float3 avg = s_SunMoonTexture.SampleLevel(s_SunMoonSampler, i.texcoord0, 12.0).rgb;   // whole-texture average
    float4 avgHsv = rgb2hsv(float4(avg, 1.0));
    float nightA = 1.0 - saturate((avgHsv.y - 0.12) / 0.15);   // moon texture is grey, sun is yellow
    float dayA = i.color0.z;                                      // sunset amount

    float2 sunPos = i.color0.xy;
    float sunRange = smoothstep(0.64, -0.24, length(sunPos));
    float3 sunCol = lerp(lerp(SD_COLOR, SS_COLOR, dayA), SN_COLOR, nightA).rgb;
    float S = 1.0 - length(pow(abs(sunPos) / lerp(SUN_SIZE, MOON_SIZE, nightA), SUN_POW));
    S = pow(saturate(S * 1.8), 1.8);
    float3 ssCol = lerp(sunCol * 2.0, float3(1.0, 1.0, 1.0), S);
    float4 col = float4(lerp(sunCol * sunRange, ssCol, S), lerp(sunRange, S, S));
    return SunMoonColor * col;
}
#endif
