// Post-Process Pipeline (v3.5.0): Bloom Bright-Pass, Separable Gaussian Blur,
// Depth-Buffer Screen-Space Ambient Occlusion (GTAO/SSAO Contact Shadows),
// Cinema ACES Filmic Tone Mapping + 1.32 TV Exposure Lift + Per-Viewport 'WASTED' Grayscale + Vignette + sRGB Gamma

cbuffer PostCB : register(b0)
{
    float2 gTexelSize;
    float  gBloomThreshold;
    float  gBloomStrength;
    float2 gBlurDir;
    float  gExposure;
    float  gVignetteStrength;
    float4 gPlayerDesat; // x..w = P1..P4 grayscale factor (0..1) for GTA 'wasted' sequence
    float4 gSplitParams; // x = activePlayers (1..4), y = rainVignette, z = nearZ (0.15), w = farZ (3600.0)
};

Texture2D gSceneTex : register(t0);
Texture2D gBloomTex : register(t1);
Texture2D<float> gDepthTex : register(t2);
SamplerState gLinearClamp : register(s0);

struct PostVSOut
{
    float4 posH : SV_POSITION;
    float2 uv   : TEXCOORD0;
};

PostVSOut PostVS(uint vid : SV_VertexID)
{
    float2 pos[3] = { float2(-1, -1), float2(-1, 3), float2(3, -1) };
    float2 uv[3]  = { float2(0, 1),   float2(0, -1), float2(2, 1) };
    PostVSOut o;
    o.posH = float4(pos[vid], 0.0f, 1.0f);
    o.uv   = uv[vid];
    return o;
}

float4 BloomBrightPS(PostVSOut input) : SV_TARGET
{
    float3 c = gSceneTex.Sample(gLinearClamp, input.uv).rgb;
    float lum = dot(c, float3(0.2126f, 0.7152f, 0.0722f));
    float soft = saturate((lum - gBloomThreshold) / max(lum, 0.001f));
    return float4(c * soft, 1.0f);
}

float4 BloomBlurPS(PostVSOut input) : SV_TARGET
{
    static const float weights[5] = { 0.227027f, 0.1945946f, 0.1216216f, 0.054054f, 0.016216f };
    float3 result = gSceneTex.Sample(gLinearClamp, input.uv).rgb * weights[0];
    float2 stepUV = gBlurDir * gTexelSize;
    [unroll]
    for (int i = 1; i < 5; ++i)
    {
        result += gSceneTex.Sample(gLinearClamp, input.uv + stepUV * i).rgb * weights[i];
        result += gSceneTex.Sample(gLinearClamp, input.uv - stepUV * i).rgb * weights[i];
    }
    return float4(result, 1.0f);
}

float3 ACESFilm(float3 x)
{
    float a = 2.51f;
    float b = 0.03f;
    float c = 2.43f;
    float d = 0.59f;
    float e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

// v3.5.0: Linearize D3D11 LH depth [0..1] -> view-space meters
float LinearizeDepth(float zNdc, float nearZ, float farZ)
{
    return (nearZ * farZ) / max(farZ - zNdc * (farZ - nearZ), 0.0001f);
}

// v3.5.0: Split-Screen-Safe Depth-Buffer GTAO / SSAO Contact Shadows
// Automatically scales from 8 radial taps (1P/2P) to 4 radial taps (3P/4P) for 60 FPS on Xbox Series S.
float ComputeContactSSAO(float2 uv)
{
    float nearZ = (gSplitParams.z > 0.01f) ? gSplitParams.z : 0.15f;
    float farZ  = (gSplitParams.w > 10.0f) ? gSplitParams.w : 3600.0f;

    float zCenterRaw = gDepthTex.SampleLevel(gLinearClamp, uv, 0).r;
    if (zCenterRaw >= 0.9994f || zCenterRaw <= 0.0001f)
        return 1.0f; // Sky or unbound depth

    float zC = LinearizeDepth(zCenterRaw, nearZ, farZ);
    if (zC > 85.0f)
        return 1.0f; // Fade out cleanly in far distance

    // Clamp sample coordinates strictly within the active split-screen viewport so borders never bleed
    float2 vpMin   = float2(0.001f, 0.001f);
    float2 vpMax   = float2(0.999f, 0.999f);
    float2 vpScale = float2(1.0f, 1.0f);
    if (gSplitParams.x > 1.5f && gSplitParams.x < 2.5f)
    {
        vpMin.y = (uv.y < 0.5f) ? 0.001f : 0.501f;
        vpMax.y = (uv.y < 0.5f) ? 0.499f : 0.999f;
        vpScale = float2(1.0f, 0.5f);
    }
    else if (gSplitParams.x >= 2.5f)
    {
        vpMin.x = (uv.x < 0.5f) ? 0.001f : 0.501f;
        vpMax.x = (uv.x < 0.5f) ? 0.499f : 0.999f;
        vpMin.y = (uv.y < 0.5f) ? 0.001f : 0.501f;
        vpMax.y = (uv.y < 0.5f) ? 0.499f : 0.999f;
        vpScale = float2(0.5f, 0.5f);
    }

    // Interleaved pixel-angle jitter eliminates banding without needing a separate blur pass
    float2 px = uv / max(gTexelSize, float2(1e-5f, 1e-5f));
    float angJitter = frac(dot(floor(px), float2(0.75487766f, 0.56984029f))) * 6.2831853f;
    float sJ = sin(angJitter);
    float cJ = cos(angJitter);

    // World-space contact radius ~0.95m projected to viewport-proportional pixels (no 2x halos in 2P-4P)
    float radiusPx = clamp(24.0f / max(zC, 1.8f), 2.5f, 16.0f);
    float2 radUV   = radiusPx * gTexelSize * vpScale;

    static const float2 kDirs[8] = {
        float2( 1.000f,  0.000f), float2(-1.000f,  0.000f),
        float2( 0.000f,  1.000f), float2( 0.000f, -1.000f),
        float2( 0.707f,  0.707f), float2(-0.707f, -0.707f),
        float2(-0.707f,  0.707f), float2( 0.707f, -0.707f)
    };

    int tapCount = (gSplitParams.x >= 2.5f) ? 4 : 8;
    float occ = 0.0f;
    float rangeM = 1.45f;

    for (int i = 0; i < tapCount; ++i)
    {
        float2 d = kDirs[i];
        float2 rotD = float2(d.x * cJ - d.y * sJ, d.x * sJ + d.y * cJ);
        float2 sUV = clamp(uv + rotD * radUV, vpMin, vpMax);
        float zS = LinearizeDepth(gDepthTex.SampleLevel(gLinearClamp, sUV, 0).r, nearZ, farZ);
        float dz = zC - zS; // positive when neighbor is closer (occluding pixel)
        float rangeCheck = smoothstep(rangeM, 0.04f, abs(dz));
        occ += smoothstep(0.03f, 0.42f, dz) * rangeCheck;
    }

    occ /= (float)tapCount;
    float distFade = saturate(1.0f - (zC - 48.0f) / 37.0f);
    // Natural, grounded contact shadows (never muddy or black-crushed)
    return saturate(1.0f - occ * 0.56f * distFade);
}

float4 CompositePS(PostVSOut input) : SV_TARGET
{
    float3 hdr = gSceneTex.Sample(gLinearClamp, input.uv).rgb;
    float3 bloom = gBloomTex.Sample(gLinearClamp, input.uv).rgb;

    // v3.5.0: Apply grounded depth-buffer GTAO/SSAO contact shadows to scene HDR
    float ao = ComputeContactSSAO(input.uv);
    float3 color = (hdr * ao + bloom * gBloomStrength) * gExposure;

    // Subtle local micro-contrast sharpening
    float3 cL = gSceneTex.Sample(gLinearClamp, input.uv + float2(-gTexelSize.x, 0)).rgb;
    float3 cR = gSceneTex.Sample(gLinearClamp, input.uv + float2( gTexelSize.x, 0)).rgb;
    float3 cU = gSceneTex.Sample(gLinearClamp, input.uv + float2(0, -gTexelSize.y)).rgb;
    float3 cD = gSceneTex.Sample(gLinearClamp, input.uv + float2(0,  gTexelSize.y)).rgb;
    float3 avgN = 0.25f * (cL + cR + cU + cD);
    color = max(color + (hdr - avgN) * 0.10f, 0.0f);

    // ACES Filmic Tone Mapping
    color = ACESFilm(color);

    // Cinema filmic S-curve contrast & gentle vibrance (deep blacks, crisp highlights, natural color)
    color = saturate(lerp(color, color * color * (3.0f - 2.0f * color), 0.14f));
    float luma = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
    color = saturate(lerp(float3(luma, luma, luma), color, 1.12f));

    // v3.4.0: Per-viewport GTA 'wasted' grayscale desaturation (preserves 1.32 TV exposure lift on live viewports!)
    float desat = gPlayerDesat.x;
    if (gSplitParams.x > 1.5f && gSplitParams.x < 2.5f)
    {
        desat = (input.uv.y < 0.5f) ? gPlayerDesat.x : gPlayerDesat.y;
    }
    else if (gSplitParams.x >= 2.5f)
    {
        if (input.uv.y < 0.5f)
            desat = (input.uv.x < 0.5f) ? gPlayerDesat.x : gPlayerDesat.y;
        else
            desat = (input.uv.x < 0.5f) ? gPlayerDesat.z : gPlayerDesat.w;
    }
    if (desat > 0.001f)
    {
        float wLuma = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
        float3 grayCol = float3(wLuma, wLuma, wLuma) * 0.86f;
        color = lerp(color, grayCol, saturate(desat));
    }

    // Gentle cinematic vignette
    float2 centered = input.uv * 2.0f - 1.0f;
    float vig = 1.0f - dot(centered, centered) * (gVignetteStrength + desat * 0.14f);
    color *= saturate(vig);

    // Single sRGB gamma encode for B8G8R8A8_UNORM backbuffer
    color = pow(max(color, 0.0001f), 1.0f / 2.2f);
    return float4(color, 1.0f);
}
