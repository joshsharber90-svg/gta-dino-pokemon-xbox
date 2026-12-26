// Native DirectX 11 PBR + 2-Cascade CSM + Transparent Glass + Day/Night Sky Shader
// Outputs linear HDR color (tone mapping, bloom, vignette, and single sRGB gamma happen in post.hlsl).

cbuffer FrameCB : register(b0)
{
    row_major float4x4 gView;
    row_major float4x4 gProj;
    row_major float4x4 gViewProj;
    row_major float4x4 gLightViewProjNear;
    row_major float4x4 gLightViewProjFar;
    float4   gCameraPos;   // xyz = pos, w = time
    float4   gSunDir;      // xyz = dir TO sun, w = sunIntensity
    float4   gSunColor;    // rgb = color, w = fog density
    float4   gFogColor;    // rgb = color, w = fog start
    float4   gSkyParams;     // x = dayFactor, y = cascadeSplitDist, z = ambientIntensity, w = nightLampBoost
    float4   gWeatherParams; // x = sunsetW, y = wetness, z = overcast, w = lightningFlash
};

cbuffer ObjectCB : register(b1)
{
    row_major float4x4 gWorld;
    row_major float4x4 gNormalMatrix;
    float4   gBaseColorFactor;
    float4   gPbrFactors;  // x = metallic, y = roughness, z = hasNormalMap, w = isSkinned
    float4   gTexFlags;    // x = hasBaseColorTex, y = hasRoughTex, z = uvScale, w = emissiveBoost
    float4   gExtraFlags;  // x = normalFlipY, y = isGlass, z = alphaCutoff, w = nightEmissive
};

cbuffer BoneCB : register(b2)
{
    row_major float4x4 gBones[96];
};

Texture2D gBaseColorTex  : register(t0);
Texture2D gNormalTex     : register(t1);
Texture2D gRoughTex      : register(t2);
Texture2D gSkyEquirect   : register(t3);
Texture2D gShadowMapNear : register(t4);
Texture2D gShadowMapFar  : register(t5);

SamplerState           gLinearWrap  : register(s0);
SamplerState           gLinearClamp : register(s1);
SamplerComparisonState gShadowCmp   : register(s2);

struct VSInput
{
    float3 pos     : POSITION;
    float3 normal  : NORMAL;
    float2 uv      : TEXCOORD0;
    float4 tangent : TANGENT;
    uint4  joints  : BLENDINDICES0;
    float4 weights : BLENDWEIGHT0;
};

struct VSOutput
{
    float4 posH          : SV_POSITION;
    float3 worldPos      : TEXCOORD0;
    float3 worldNormal   : TEXCOORD1;
    float4 worldTangent  : TEXCOORD2;
    float2 uv            : TEXCOORD3;
    float4 shadowPosNear : TEXCOORD4;
    float4 shadowPosFar  : TEXCOORD5;
};

void ApplySkinning(VSInput input, out float3 localPos, out float3 localNorm, out float3 localTan)
{
    if (gPbrFactors.w > 0.5f)
    {
        float4 p = float4(input.pos, 1.0f);
        float3 n = input.normal;
        float3 t = input.tangent.xyz;
        float4 skinnedPos = 0.0f;
        float3 skinnedN = 0.0f;
        float3 skinnedT = 0.0f;

        [unroll]
        for (int i = 0; i < 4; ++i)
        {
            float w = input.weights[i];
            if (w > 0.0001f)
            {
                uint idx = min(input.joints[i], 95u);
                row_major float4x4 m = gBones[idx];
                skinnedPos += mul(p, m) * w;
                skinnedN   += mul(n, (float3x3)m) * w;
                skinnedT   += mul(t, (float3x3)m) * w;
            }
        }
        localPos  = skinnedPos.xyz;
        localNorm = normalize(skinnedN + 1e-5f);
        localTan  = normalize(skinnedT + 1e-5f);
    }
    else
    {
        localPos  = input.pos;
        localNorm = input.normal;
        localTan  = input.tangent.xyz;
    }
}

VSOutput MainVS(VSInput input)
{
    VSOutput o;
    float3 lp, ln, lt;
    ApplySkinning(input, lp, ln, lt);

    float4 worldP = mul(float4(lp, 1.0f), gWorld);
    o.worldPos      = worldP.xyz;
    o.posH          = mul(worldP, gViewProj);
    o.worldNormal   = normalize(mul(ln, (float3x3)gNormalMatrix));
    o.worldTangent  = float4(normalize(mul(lt, (float3x3)gWorld)), input.tangent.w);
    o.uv            = input.uv * abs(gTexFlags.z); // negative uvScale marks grass (see MainPS)
    o.shadowPosNear = mul(worldP, gLightViewProjNear);
    o.shadowPosFar  = mul(worldP, gLightViewProjFar);
    return o;
}

float4 ShadowVS(VSInput input) : SV_POSITION
{
    float3 lp, ln, lt;
    ApplySkinning(input, lp, ln, lt);
    float4 worldP = mul(float4(lp, 1.0f), gWorld);
    return mul(worldP, gLightViewProjNear);
}

static const float PI = 3.14159265359f;

float2 DirToEquirectUV(float3 d)
{
    float3 n = normalize(d);
    float u = atan2(n.z, n.x) / (2.0f * PI) + 0.5f;
    float v = asin(clamp(n.y, -1.0f, 1.0f)) / PI + 0.5f;
    return float2(u, 1.0f - v);
}

float DistributionGGX(float NdotH, float roughness)
{
    float a  = roughness * roughness;
    float a2 = a * a;
    float d  = (NdotH * NdotH) * (a2 - 1.0f) + 1.0f;
    return a2 / max(PI * d * d, 0.0001f);
}

float GeometrySchlickGGX(float NdotV, float roughness)
{
    float r = roughness + 1.0f;
    float k = (r * r) / 8.0f;
    return NdotV / max(NdotV * (1.0f - k) + k, 0.0001f);
}

float GeometrySmith(float NdotV, float NdotL, float roughness)
{
    return GeometrySchlickGGX(NdotV, roughness) * GeometrySchlickGGX(NdotL, roughness);
}

float3 FresnelSchlick(float cosTheta, float3 F0)
{
    return F0 + (1.0f - F0) * pow(saturate(1.0f - cosTheta), 5.0f);
}

float3 FresnelSchlickRoughness(float cosTheta, float3 F0, float roughness)
{
    float invR = 1.0f - roughness;
    return F0 + (max(float3(invR, invR, invR), F0) - F0) * pow(saturate(1.0f - cosTheta), 5.0f);
}

float SampleShadowCascade(Texture2D smap, float4 shadowPos, float NdotL, float biasScale)
{
    float3 proj = shadowPos.xyz / max(shadowPos.w, 0.0001f);
    float2 uv = float2(proj.x * 0.5f + 0.5f, -proj.y * 0.5f + 0.5f);
    if (uv.x < 0.01f || uv.x > 0.99f || uv.y < 0.01f || uv.y > 0.99f || proj.z > 1.0f || proj.z < 0.0f)
        return 1.0f;

    float bias = max(0.0018f * (1.0f - NdotL), 0.0005f) * biasScale;
    float texel = 1.0f / 2048.0f;
    float shadow = 0.0f;
    [unroll]
    for (int x = -1; x <= 1; ++x)
    {
        [unroll]
        for (int y = -1; y <= 1; ++y)
        {
            shadow += smap.SampleCmpLevelZero(gShadowCmp, uv + float2(x, y) * texel, proj.z - bias);
        }
    }
    return shadow / 9.0f;
}

float SampleCSM(float4 shadowNear, float4 shadowFar, float camDist, float NdotL)
{
    float splitDist = max(gSkyParams.y, 28.0f);
    if (camDist < splitDist * 0.85f)
        return SampleShadowCascade(gShadowMapNear, shadowNear, NdotL, 1.0f);
    if (camDist < splitDist * 1.05f)
    {
        float t = saturate((camDist - splitDist * 0.85f) / (splitDist * 0.20f));
        float sN = SampleShadowCascade(gShadowMapNear, shadowNear, NdotL, 1.0f);
        float sF = SampleShadowCascade(gShadowMapFar,  shadowFar,  NdotL, 1.6f);
        return lerp(sN, sF, t);
    }
    return SampleShadowCascade(gShadowMapFar, shadowFar, NdotL, 1.6f);
}

float3 SampleSkyColor(float3 dir)
{
    float dayF = gSkyParams.x;
    float3 rawSky = pow(max(gSkyEquirect.Sample(gLinearClamp, DirToEquirectUV(dir)).rgb, 0.0001f), 2.2f);
    float3 nightTint = float3(0.05f, 0.08f, 0.17f);
    float3 sunsetTint = float3(1.18f, 0.72f, 0.48f);
    float sunsetWeight = saturate(1.0f - abs(dayF - 0.35f) * 3.2f) * 0.65f;
    float3 dayCol = lerp(rawSky, rawSky * sunsetTint, sunsetWeight);
    return lerp(nightTint + rawSky * 0.08f, dayCol, saturate(dayF));
}


float Hash21(float2 p)
{
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float ValueNoise2D(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0f - 2.0f * f);
    float a = Hash21(i);
    float b = Hash21(i + float2(1.0f, 0.0f));
    float c = Hash21(i + float2(0.0f, 1.0f));
    float d = Hash21(i + float2(1.0f, 1.0f));
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float4 MainPS(VSOutput input) : SV_TARGET
{
    float4 baseSample = float4(1.0f, 1.0f, 1.0f, 1.0f);
    if (gTexFlags.x > 0.5f)
    {
        baseSample = gBaseColorTex.Sample(gLinearWrap, input.uv);
        baseSample.rgb = pow(max(baseSample.rgb, 0.0001f), 2.2f);
        if (gTexFlags.z < 0.0f)
        {
            // Grass: break up the repeating tile by blending a rotated, rescaled second sample,
            // plus subtle large-scale world-space brightness variation.
            float2 uvB = float2(input.uv.x * 0.62f - input.uv.y * 0.78f, input.uv.x * 0.78f + input.uv.y * 0.62f) * 0.53f + float2(0.37f, 0.61f);
            float3 sampleB = pow(max(gBaseColorTex.Sample(gLinearWrap, uvB).rgb, 0.0001f), 2.2f);
            float2 wp = input.worldPos.xz;
            float macro = sin(wp.x * 0.071f + sin(wp.y * 0.053f) * 1.7f) * sin(wp.y * 0.067f - sin(wp.x * 0.041f) * 1.3f);
            float blend = saturate(0.5f + 0.5f * sin(wp.x * 0.113f + wp.y * 0.089f) * cos(wp.y * 0.097f - wp.x * 0.059f));
            baseSample.rgb = lerp(baseSample.rgb, sampleB, 0.35f + 0.3f * blend);
            baseSample.rgb *= 1.0f + 0.10f * macro;
        }
    }
    float4 baseCol = baseSample * gBaseColorFactor;
    if (gExtraFlags.z > 0.01f && baseCol.a < gExtraFlags.z)
        discard;

    float3 albedo = baseCol.rgb;
    float alpha = baseCol.a;

    float metallic = gPbrFactors.x;
    float roughness = gPbrFactors.y;
    if (gTexFlags.y > 0.5f)
    {
        float4 mr = gRoughTex.Sample(gLinearWrap, input.uv);
        roughness = clamp(mr.g * roughness, 0.04f, 1.0f);
        metallic  = clamp(mr.b * metallic, 0.0f, 1.0f);
    }
    else
    {
        roughness = clamp(roughness, 0.04f, 1.0f);
    }

    float3 N = normalize(input.worldNormal);
    if (gPbrFactors.z > 0.5f)
    {
        float3 T = normalize(input.worldTangent.xyz - N * dot(N, input.worldTangent.xyz));
        float3 B = normalize(cross(N, T) * input.worldTangent.w);
        float3 mapN = gNormalTex.Sample(gLinearWrap, input.uv).xyz * 2.0f - 1.0f;
        if (gExtraFlags.x > 0.5f)
            mapN.y = -mapN.y;
        N = normalize(T * mapN.x + B * mapN.y + N * mapN.z);
    }

    float3 camVec = gCameraPos.xyz - input.worldPos;
    float camDist = length(camVec);

    // v2.4.0 Video-level up-close world-space micro-detail for grass, asphalt, concrete & facades
    float detailFade = saturate(1.0f - (camDist - 16.0f) / 48.0f);
    if (detailFade > 0.01f && gExtraFlags.y < 0.5f && gTexFlags.w < 0.1f)
    {
        float2 wp = input.worldPos.xz;
        if (input.worldNormal.y > 0.85f && input.worldPos.y < 0.65f)
        {
            float nMacro = ValueNoise2D(wp * 0.42f);
            float nMid   = ValueNoise2D(wp * 3.8f);
            float nFine  = ValueNoise2D(wp * 16.5f);
            float nMicro = ValueNoise2D(wp * 42.0f);
            bool isGrass = (albedo.g > albedo.r * 1.12f && albedo.g > albedo.b * 1.12f);
            bool isWater = (albedo.b > albedo.r * 1.25f && albedo.b > albedo.g * 1.02f);
            if (isGrass)
            {
                // Multi-octave grass blades, sun-kissed tips, soil depth & dew specular
                float blades = saturate(nFine * 0.55f + nMicro * 0.45f);
                float patch  = (nMacro - 0.5f) * 0.24f + (nMid - 0.5f) * 0.14f;
                float3 lushTip  = albedo * float3(1.18f, 1.26f, 0.92f);
                float3 soilRoot = albedo * float3(0.62f, 0.58f, 0.42f);
                float3 grassCol = lerp(soilRoot, lushTip, blades) * (1.0f + patch);
                albedo = lerp(albedo, grassCol, detailFade * 0.82f);
                float gx = (ValueNoise2D(wp * 18.0f + float2(0.15f, 0.0f)) - nFine) * 1.4f;
                float gz = (ValueNoise2D(wp * 18.0f + float2(0.0f, 0.15f)) - nFine) * 1.4f;
                N = normalize(N + float3(gx, 0.0f, gz) * detailFade * 0.42f);
                roughness = clamp(lerp(roughness, 0.58f + (1.0f - blades) * 0.34f, detailFade * 0.75f), 0.22f, 0.98f);
            }
            else if (isWater)
            {
                // v2.4 Realistic Animated OKC Water (Bricktown Canal, Myriad & Scissortail Ponds)
                float t = gCameraPos.w;
                float2 w1 = wp * 0.65f + float2(t * 0.35f, t * 0.22f);
                float2 w2 = wp * 1.45f + float2(-t * 0.28f, t * 0.41f);
                float2 w3 = wp * 3.10f + float2(t * 0.55f, -t * 0.48f);
                float h1 = sin(w1.x * 2.1f + cos(w1.y * 1.9f)) * 0.5f + cos(w2.x * 1.7f - w2.y * 2.3f) * 0.35f;
                float h2 = (ValueNoise2D(w3) - 0.5f) * 0.65f;
                float wx = cos(w1.x * 2.1f) * 0.26f - sin(w2.x * 1.7f) * 0.20f + h2 * 0.28f;
                float wz = -sin(w1.y * 1.9f) * 0.26f + cos(w2.y * 2.3f) * 0.20f + (ValueNoise2D(w3 + float2(1.7f, 0.9f)) - 0.5f) * 0.28f;
                N = normalize(float3(wx, 1.0f, wz));
                float3 Vw = normalize(camVec);
                float fresW = pow(saturate(1.0f - max(dot(N, Vw), 0.0f)), 4.0f);
                float3 deepWater = float3(0.02f, 0.11f, 0.18f);
                float3 shallowTeal = float3(0.05f, 0.24f, 0.30f);
                albedo = lerp(deepWater, shallowTeal, saturate(0.45f + h1 * 0.35f));
                metallic = 0.05f;
                roughness = 0.06f + saturate(abs(h2)) * 0.08f;
                // Add crisp Fresnel sky tint directly via albedo boost for grazing angles
                albedo = lerp(albedo, float3(0.32f, 0.52f, 0.68f), fresW * 0.48f);
            }
            else if (!isWater)
            {
                float lum = dot(albedo, float3(0.299f, 0.587f, 0.114f));
                if (lum < 0.14f)
                {
                    // Asphalt aggregate grain & subtle micro-sparkle
                    float agg = (nMicro - 0.5f) * 0.30f + (nFine - 0.5f) * 0.18f + (nMacro - 0.5f) * 0.10f;
                    albedo = max(albedo * (1.0f + agg * detailFade), 0.004f);
                    float ax = (ValueNoise2D(wp * 28.0f + float2(0.1f, 0.0f)) - nMicro) * 0.9f;
                    float az = (ValueNoise2D(wp * 28.0f + float2(0.0f, 0.1f)) - nMicro) * 0.9f;
                    N = normalize(N + float3(ax, 0.0f, az) * detailFade * 0.28f);
                    roughness = clamp(lerp(roughness, 0.56f + nFine * 0.32f, detailFade * 0.7f), 0.35f, 0.96f);
                }
                else
                {
                    // Concrete sidewalk grain & subtle expansion joints every 2.0m
                    float2 joint = abs(frac(wp * 0.5f) - 0.5f);
                    float seam = smoothstep(0.475f, 0.495f, max(joint.x, joint.y));
                    float grain = (nFine - 0.5f) * 0.14f + (nMicro - 0.5f) * 0.10f;
                    albedo = max(albedo * (1.0f + grain * detailFade) * (1.0f - seam * 0.18f * detailFade), 0.01f);
                    roughness = clamp(roughness + (nFine - 0.5f) * 0.12f * detailFade, 0.30f, 0.96f);
                }
            }
        }
        else if (abs(input.worldNormal.y) < 0.45f)
        {
            // Subtle crisp architectural grain on close building facades
            float2 fp = float2(input.worldPos.x + input.worldPos.z, input.worldPos.y);
            float fg = (ValueNoise2D(fp * 6.5f) - 0.5f) * 0.10f;
            albedo = max(albedo * (1.0f + fg * detailFade * 0.65f), 0.005f);
        }
    }
    // v2.4: Dynamic Oklahoma Rain Wet-Road Sheen & Roughness Modulation
    float wet = saturate(gWeatherParams.y);
    if (wet > 0.05f && input.worldNormal.y > 0.85f && input.worldPos.y < 0.35f)
    {
        float puddle = smoothstep(0.38f, 0.68f, ValueNoise2D(input.worldPos.xz * 0.14f));
        float wetLocal = saturate(wet * (0.68f + 0.32f * puddle));
        albedo *= (1.0f - wetLocal * 0.24f);
        roughness = lerp(roughness, 0.12f, wetLocal * 0.82f);
    }

    float3 V = camVec / max(camDist, 0.0001f);
    float3 L = normalize(gSunDir.xyz);
    float3 H = normalize(V + L);

    float NdotV = max(dot(N, V), 0.001f);
    float NdotL = max(dot(N, L), 0.0f);
    float NdotH = max(dot(N, H), 0.0f);
    float HdotV = max(dot(H, V), 0.0f);

    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), albedo, metallic);
    float3 F  = FresnelSchlick(HdotV, F0);
    float  D  = DistributionGGX(NdotH, roughness);
    float  G  = GeometrySmith(NdotV, NdotL, roughness);

    float3 spec = (D * G * F) / max(4.0f * NdotV * NdotL, 0.001f);
    float3 kD   = (1.0f - F) * (1.0f - metallic);

    float shadow = SampleCSM(input.shadowPosNear, input.shadowPosFar, camDist, NdotL);
    float3 radiance = gSunColor.rgb * gSunDir.w;
    float3 Lo = (kD * albedo / PI + spec) * radiance * NdotL * shadow;

    // Sky hemisphere + IBL reflection
    float3 R = reflect(-V, N);
    float3 skySpec = SampleSkyColor(R);
    float dayF = gSkyParams.x;
    float3 skyUp = lerp(float3(0.07f, 0.10f, 0.18f), float3(0.45f, 0.62f, 0.88f), dayF);
    float3 groundDown = lerp(float3(0.04f, 0.05f, 0.07f), float3(0.24f, 0.22f, 0.18f), dayF);
    float3 hemiIrradiance = lerp(groundDown, skyUp, N.y * 0.5f + 0.5f) * gSkyParams.z;

    float3 F_ibl = FresnelSchlickRoughness(NdotV, F0, roughness);
    float3 kD_ibl = (1.0f - F_ibl) * (1.0f - metallic);
    float specIblScale = (1.0f - roughness) * (1.0f - roughness);
    float3 ambient = (kD_ibl * albedo * hemiIrradiance * 0.92f) + (F_ibl * skySpec * specIblScale * 0.55f);

    // Solid reflective glass skyscrapers & windshields (never see-through/clear!)
    if (gExtraFlags.y > 0.5f)
    {
        float fresnelGlass = pow(saturate(1.0f - NdotV), 2.5f);
        ambient += skySpec * (0.22f + 0.65f * fresnelGlass);
        alpha = 1.0f;
    }

    float emissive = gTexFlags.w;
    if (gExtraFlags.w > 0.5f)
        emissive *= gSkyParams.w; // streetlights glow brightly at dusk/night

    float3 color = ambient + Lo + albedo * emissive;

    // Subtle atmospheric horizon haze (max 0.34 so distant OKC skyline stays 100% solid & crisp!)
    float fogFactor = 1.0f - exp(-max(camDist - gFogColor.w, 0.0f) * gSunColor.w);
    fogFactor = saturate(fogFactor * 0.34f);
    color = lerp(color, gFogColor.rgb, fogFactor);

    return float4(max(color, 0.0f), alpha);
}

// ============================================================
// SKYBOX PASS (Linear HDR output)
// ============================================================
struct SkyVSOut
{
    float4 posH : SV_POSITION;
    float3 dir  : TEXCOORD0;
};

SkyVSOut SkyVS(uint vid : SV_VertexID)
{
    float2 pos[3] = { float2(-1, -1), float2(-1, 3), float2(3, -1) };
    SkyVSOut o;
    o.posH = float4(pos[vid], 0.99999f, 1.0f);

    float aspect = gProj._22 / max(gProj._11, 0.0001f);
    float tanHalfFov = 1.0f / max(gProj._22, 0.0001f);
    float3 viewRay = normalize(float3(pos[vid].x * aspect * tanHalfFov, pos[vid].y * tanHalfFov, 1.0f));
    float3x3 invViewRot = transpose((float3x3)gView);
    o.dir = normalize(mul(viewRay, invViewRot));
    return o;
}

float4 SkyPS(SkyVSOut input) : SV_TARGET
{
    float3 dir = normalize(input.dir);
    float3 sky = SampleSkyColor(dir);
    float3 sunD = normalize(gSunDir.xyz);
    float sunDot = max(dot(dir, sunD), 0.0f);
    float yUp = saturate(dir.y);

    // v2.4: True Multi-Band Oklahoma Golden-Hour Sunset & Sunrise Sky!
    // gWeatherParams: x = sunsetW (0..1), y = wetness (0..1), z = overcast (0..1), w = lightningFlash (0..1)
    float sunsetW = saturate(gWeatherParams.x);
    if (sunsetW > 0.01f)
    {
        float3 colHorizon = float3(1.05f, 0.42f, 0.16f); // Molten tangerine / coral horizon
        float3 colMid     = float3(0.76f, 0.24f, 0.42f); // Warm crimson -> magenta band
        float3 colZenith  = float3(0.11f, 0.12f, 0.32f); // Deep Oklahoma twilight indigo
        float3 okSunset   = lerp(colHorizon, colMid, smoothstep(0.00f, 0.26f, yUp));
        okSunset          = lerp(okSunset, colZenith, smoothstep(0.22f, 0.72f, yUp));
        // Wide Mie sunset glow around the sun along the horizon!
        float mieHalo = pow(sunDot, 5.0f) * pow(1.0f - yUp, 1.8f);
        okSunset += float3(1.35f, 0.68f, 0.24f) * mieHalo * 0.85f;
        sky = lerp(sky, okSunset, sunsetW * 0.82f);
    }

    // Overcast & Oklahoma Storm Cloud darkening + Lightning Sky Flash!
    float stormW = saturate(max(gWeatherParams.y, gWeatherParams.z * 0.75f));
    float3 stormSky = lerp(float3(0.28f, 0.32f, 0.38f), float3(0.12f, 0.14f, 0.20f), yUp);
    sky = lerp(sky, stormSky, stormW * 0.65f);
    sky += float3(0.75f, 0.82f, 1.0f) * saturate(gWeatherParams.w) * (0.45f + 0.55f * (1.0f - yUp));

    // Molten gold sun disc + HDR Mie halo for ACES bloom!
    float sunDisc = pow(sunDot, 260.0f) * 4.2f + pow(sunDot, 14.0f) * (0.38f + 0.55f * sunsetW);
    sky += gSunColor.rgb * sunDisc * gSkyParams.x * (1.0f - stormW * 0.85f);

    // Horizon atmospheric blend
    float horiz = pow(1.0f - saturate(abs(dir.y)), 4.0f);
    sky = lerp(sky, gFogColor.rgb, horiz * 0.42f);
    return float4(max(sky, 0.0f), 1.0f);
}
