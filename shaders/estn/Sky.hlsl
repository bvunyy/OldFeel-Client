// Part of OldFeel (GPL-3.0). Port of ESTN Shaders, Copyright (C) 2020 FlameRender Studios (Eldeston),
// GPL-3.0: https://github.com/Eldeston/ESTN-Shaders. Modified for RenderDragon by OldFeel.
// ESTN Shaders sky, ported to RenderDragon (Sky.material.bin).
// Original: ESTN Shaders by Eldeston (sky.vertex.hlsl).
// Interface kept identical to the game's shader: same constant buffer layout, inputs and outputs.
#include "estn_common.hlsli"

cbuffer VertexUniforms : register(b0) {
    float4 u_viewProj[4];          // offset 0
#ifndef INSTANCING
    float4 u_model[16];            // offset 64 (4 matrices)
#endif
    float4 FogColor;               // 320 (64 when instanced)
    float4 SkyColor;               // 336 (80 when instanced)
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

    // ESTN: pick the sky colour from how bright the game's sky is (night / sunset / day),
    // fade to fog in rain, then a three-step gradient towards the horizon.
    float4 hsv = rgb2hsv(SkyColor);
    float value = saturate((hsv.z - 0.1) / 0.9);
    float rainA = estnRainFromSky(SkyColor);
    float4 sky = lerp(MIX2(N_COLOR, S_COLOR, D_COLOR, value), FogColor, rainA);
    float gradient = i.color0.x;               // 0 overhead, 1 at the horizon (the game's fog factor)
    o.color0 = MIX2(sky, float4(FogColor.rgb * 1.8, 1.0), FogColor, gradient);
    return o;
}
#endif

#ifdef FRAGMENT
float4 main(V2F i) : SV_TARGET {
    return i.color0;
}
#endif
