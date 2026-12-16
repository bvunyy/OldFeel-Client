// Part of OldFeel (GPL-3.0). Port of ESTN Shaders, Copyright (C) 2020 FlameRender Studios (Eldeston),
// GPL-3.0: https://github.com/Eldeston/ESTN-Shaders. Modified for RenderDragon by OldFeel.
// ESTN custom clouds (CCLOUDS), ported to RenderDragon (Clouds.material.bin): day / sunset / night
// cloud colours picked from the game's cloud colour, lighter tops and more see-through bottoms.
// The game's own distance fade and sub-pixel jitter are kept.
#include "estn_common.hlsli"

#define GRADIENT_A1 1.0
#define GRADIENT_A2 0.64
#define GRADIENT_B1 1.0
#define GRADIENT_B2 0.8

cbuffer VertexUniforms : register(b0) {
    float4 u_proj[4];              // 0
    float4 u_view[4];              // 64
#ifndef INSTANCING
    float4 u_model[16];            // 128
#endif
    float4 CloudColor;             // 384 (128 when instanced)
    float4 DistanceControl;        // 400
    float4 SubPixelOffset;         // 416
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
    float4 view = world.x * u_view[0] + world.y * u_view[1] + world.z * u_view[2] + u_view[3];
    // projection with the game's sub-pixel offset, as in its own shader
    float4 cx = float4(u_proj[0].x, u_proj[1].x, u_proj[2].x + SubPixelOffset.x, u_proj[3].x);
    float4 cy = float4(u_proj[0].y, u_proj[1].y, u_proj[2].y - SubPixelOffset.y, u_proj[3].y);
    float4 cz = float4(u_proj[0].z, u_proj[1].z, u_proj[2].z, u_proj[3].z);
    float4 cw = float4(u_proj[0].w, u_proj[1].w, u_proj[2].w, u_proj[3].w);
    o.position = float4(dot(cx, view), dot(cy, view), dot(cz, view), dot(cw, view));
    o.worldPos = world;
    o.texcoord0 = i.texcoord0;

    float value = pow(saturate(max(CloudColor.r, max(CloudColor.g, CloudColor.b)) * 1.2), 1.2);
    value = saturate((value - 0.35) / 0.65);
    float gradient = saturate(i.position.y);
    float4 c = float4(1.0, 1.0, 1.0, i.color0.a);
    c.a *= lerp(GRADIENT_A1, GRADIENT_A2, gradient);
    c.rgb *= lerp(GRADIENT_B1, GRADIENT_B2, gradient);
    c *= MIX2(CN_COLOR, CS_COLOR, CD_COLOR, value);
    float fade = max(1.0 - max(length(world) / DistanceControl.x - 0.9, 0.0), 0.0);
    c.a *= fade * CloudColor.a;
    o.color0 = c;
    return o;
}
#endif

#ifdef FRAGMENT
float4 main(V2F i) : SV_TARGET {
    return i.color0;
}
#endif
