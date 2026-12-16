// Part of OldFeel (GPL-3.0). Port of ESTN Shaders, Copyright (C) 2020 FlameRender Studios (Eldeston),
// GPL-3.0: https://github.com/Eldeston/ESTN-Shaders. Modified for RenderDragon by OldFeel.
// ESTN custom stars (CSTAR), ported to RenderDragon (Stars.material.bin): every star gets a random
// colour and brightness. RenderDragon gives this shader no time, so the twinkle is a fixed
// brightness per star instead of an animation.
#include "estn_common.hlsli"

#define STAR_B 3.0   // ESTN starB

cbuffer VertexUniforms : register(b0) {
    float4 u_viewProj[4];
#ifndef INSTANCING
    float4 u_model[16];
#endif
};

cbuffer FragmentUniforms : register(b1) {
    float4 StarsColor;
};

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
    float4 color0 : COLOR0;
    float2 texcoord0 : TEXCOORD0;
    float3 worldPos : TEXCOORD3;
};

float3 rand33(float3 n) {
    return frac(sin(float3(dot(n, float3(12.9898, 4.1414, 78.233)), dot(n, float3(4.1414, 78.233, 314.13)),
                           dot(n, float3(78.233, 314.13, 12.9898)))) * 10000.0);
}

#ifdef VERTEX
V2F main(VSIn i) {
    V2F o;
    float4 p = float4(i.position, 1.0);
#ifdef INSTANCING
    float3 world = float3(dot(p, i.i0), dot(p, i.i1), dot(p, i.i2));
#else
    float3 world = (p.x * u_model[0] + p.y * u_model[1] + p.z * u_model[2] + u_model[3]).xyz;
#endif
    o.position = world.x * u_viewProj[0] + world.y * u_viewProj[1] + world.z * u_viewProj[2] + u_viewProj[3];
    o.worldPos = world;
    o.texcoord0 = i.texcoord0;
    // one colour per star: the star's rounded position picks it
    float3 seed = floor(i.position * 0.5);
    float twinkle = abs(cos(dot(seed, float3(1.0, 2.0, 1.0)))) * STAR_B;
    o.color0 = float4(rand33(seed) * twinkle, i.color0.a);
    return o;
}
#endif

#ifdef FRAGMENT
float4 main(V2F i) : SV_TARGET {
    float a = i.color0.a * StarsColor.a;
    return float4(i.color0.rgb * StarsColor.rgb * a, a);
}
#endif
