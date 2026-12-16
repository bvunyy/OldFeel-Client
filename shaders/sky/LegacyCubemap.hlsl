// OldFeel sky cube (LegacyCubemap.material.bin): fixes pack skies for today's renderer.
//  - Height: in game (not the menu panorama) the cube is moved up 0.205, the offset the community
//    RenderDragonCubemapFix found to match Java / the old renderer (MCPE-164447).
//  - Four-sky sheets: old-engine sky packs (Luz and similar) put day / night / sunset skies on each
//    face in a 2x2 sheet (bottom-right blank white) and picked one with their own shader. Detected
//    per face from the blank quarter; day / sunset / night are blended from FogColor like those packs
//    did. This material gets no FogColor of its own: the entry is added to its binding table so the
//    value the game last set (for the sky / terrain) is read. If it reads as zero, the day sky is used.
// Everything else is the game's own shader, per pass.

cbuffer VertexUniforms : register(b0) {
    float4 u_modelViewProj[4];
    float4 CubemapRotation[4];
};

cbuffer FragmentUniforms : register(b1) {
#if defined(PASS_ForceForwardPBROpaque)
    float4 PreExposureEnabled;      // 0
#elif defined(PASS_TransparentDegamma)
    float4 ColorGrading_OptimizeGammaCorrection;   // 0
#endif
    float4 FogColor;                // added by OldFeel: 16 (0 in Transparent)
};

Texture2D s_MatTexture : register(t0);
SamplerState s_MatSampler : register(s0);
#if defined(PASS_ForceForwardPBROpaque)
Texture2D s_PreviousFrameAverageLuminance : register(t1);
SamplerState s_LuminanceSampler : register(s1);
#endif

struct VSIn {
    float3 position : POSITION;
    float2 texcoord0 : TEXCOORD0;
};

struct V2F {
    float4 position : SV_POSITION;
    float2 texcoord0 : TEXCOORD0;
};

#define HEIGHT_FIX 0.205

#ifdef VERTEX
V2F main(VSIn i) {
    V2F o;
    float3 p = i.position;
    if (CubemapRotation[0].z == 0.0) p.y += HEIGHT_FIX;   // in game; the menu panorama is rotated
    float4 r = p.x * CubemapRotation[0] + p.y * CubemapRotation[1] + p.z * CubemapRotation[2] + CubemapRotation[3];
    o.position = r.x * u_modelViewProj[0] + r.y * u_modelViewProj[1] + r.z * u_modelViewProj[2] + r.w * u_modelViewProj[3];
    o.texcoord0 = i.texcoord0;
    return o;
}
#endif

#ifdef FRAGMENT
bool isSheet() {
    // blank white bottom-right quarter
    float3 a = s_MatTexture.SampleLevel(s_MatSampler, float2(0.75, 0.75), 0).rgb;
    float3 b = s_MatTexture.SampleLevel(s_MatSampler, float2(0.62, 0.90), 0).rgb;
    float3 c = s_MatTexture.SampleLevel(s_MatSampler, float2(0.90, 0.62), 0).rgb;
    return min(min(min(a.r, a.g), min(b.r, b.g)), min(min(c.r, c.g), min(min(a.b, b.b), c.b))) > 0.9;
}

float4 main(V2F i) : SV_TARGET {
    float4 col;
    if (isSheet()) {
        float2 uv = i.texcoord0 * 0.499;                       // same quarters as the packs' own shaders
        float4 day = s_MatTexture.Sample(s_MatSampler, uv);
        float4 night = s_MatTexture.Sample(s_MatSampler, uv + float2(0.501, 0.0));
        float4 sunset = s_MatTexture.Sample(s_MatSampler, uv + float2(0.0, 0.501));
        float3 fog = FogColor.rgb;
        float n = 0.0, s = 0.0;
        if (dot(fog, float3(1, 1, 1)) > 0.001) {
            n = pow(saturate(1.0 - fog.r * 1.5), 1.2);         // as those packs: night from the fog's red
            s = saturate((fog.r - fog.b) * 2.5) * (1.0 - n);   // sunrise / sunset: orange fog
        }
        col = lerp(lerp(day, sunset, s), night, n);
    } else {
        col = s_MatTexture.Sample(s_MatSampler, i.texcoord0);
    }

#if defined(PASS_ForceForwardPBROpaque)
    if (PreExposureEnabled.x > 0.0) {
        float lum = s_PreviousFrameAverageLuminance.Sample(s_LuminanceSampler, float2(0.5, 0.5)).r;
        col.rgb *= 0.18 / lum + 0.0001;
    }
#elif defined(PASS_TransparentDegamma)
    float3 srgb = col.rgb;
    float3 exact = lerp(pow((srgb + 0.055) * 0.947867299, 2.4), srgb * 0.0773993808, step(srgb, 0.04045));
    float3 fast = pow(max(srgb, 0.0), 2.2);
    col.rgb = ColorGrading_OptimizeGammaCorrection.x != 0.0 ? fast : exact;
#endif
    return col;
}
#endif
