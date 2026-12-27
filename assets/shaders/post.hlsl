// Post-Process Pipeline: Bloom Bright-Pass, Separable Gaussian Blur, Cinema ACES Filmic Tone Mapping + Vibrance + Vignette + sRGB Gamma

cbuffer PostCB : register(b0)
{
    float2 gTexelSize;
    float  gBloomThreshold;
    float  gBloomStrength;
    float2 gBlurDir;
    float  gExposure;
    float  gVignetteStrength;
    float4 gPlayerDesat; // x..w = P1..P4 grayscale factor (0..1) for GTA 'wasted' sequence
    float4 gSplitParams; // x = activePlayers (1..4), y = rainVignette, z,w = pad
};

Texture2D gSceneTex : register(t0);
Texture2D gBloomTex : register(t1);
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

float4 CompositePS(PostVSOut input) : SV_TARGET
{
    float3 hdr = gSceneTex.Sample(gLinearClamp, input.uv).rgb;
    float3 bloom = gBloomTex.Sample(gLinearClamp, input.uv).rgb;
    float3 color = (hdr + bloom * gBloomStrength) * gExposure;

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
