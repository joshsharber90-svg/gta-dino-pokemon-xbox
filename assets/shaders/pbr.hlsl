// GTA Dinosaur Pokemon - Xbox Series S DirectX 11 PBR + Shadows + Skinning Shader

cbuffer FrameCB : register(b0)
{
    row_major float4x4 gView;
    row_major float4x4 gProj;
    row_major float4x4 gViewProj;
    row_major float4x4 gLightViewProj;
    float4 gCameraPos;      // xyz = pos, w = time
    float4 gSunDir;         // xyz = normalized dir TO sun, w = sun intensity
    float4 gSunColor;       // rgb = sun color, w = fog density
    float4 gFogColor;       // rgb = horizon fog color, w = fog start
};

cbuffer ObjectCB : register(b1)
{
    row_major float4x4 gWorld;
    row_major float4x4 gNormalMatrix;
    float4 gBaseColorFactor;
    float4 gPbrFactors;     // x = metallic, y = roughness, z = hasNormalMap, w = isSkinned
    float4 gTexFlags;       // x = hasBaseColorTex, y = hasRoughTex, z = uvScale, w = emissiveBoost
    float4 gExtraFlags;     // x = normalFlipY (1 = DirectX-convention normal map, e.g. Poly Haven city textures)
};

cbuffer BoneCB : register(b2)
{
    row_major float4x4 gBones[96];
};

Texture2D gBaseColorTex : register(t0);
Texture2D gNormalTex    : register(t1);
Texture2D gRoughTex     : register(t2);
Texture2D gShadowMap    : register(t3);
Texture2D gSkyEquirect  : register(t4);

SamplerState gLinearWrap  : register(s0);
SamplerState gLinearClamp : register(s1);
SamplerComparisonState gShadowSampler : register(s2);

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
    float4 posH       : SV_POSITION;
    float3 worldPos   : TEXCOORD0;
    float3 worldNorm  : TEXCOORD1;
    float4 worldTang  : TEXCOORD2;
    float2 uv         : TEXCOORD3;
    float4 shadowPos  : TEXCOORD4;
};

float4x4 ComputeSkinMatrix(uint4 joints, float4 weights)
{
    float wSum = weights.x + weights.y + weights.z + weights.w;
    if (wSum < 0.0001f)
    {
        return float4x4(
            1, 0, 0, 0,
            0, 1, 0, 0,
            0, 0, 1, 0,
            0, 0, 0, 1
        );
    }
    float4 w = weights / wSum;
    uint4 j = min(joints, uint4(95, 95, 95, 95));
    return gBones[j.x] * w.x +
           gBones[j.y] * w.y +
           gBones[j.z] * w.z +
           gBones[j.w] * w.w;
}

// ============================================================
// SHADOW PASS
// ============================================================
float4 ShadowVS(VSInput input) : SV_POSITION
{
    float4 localPos = float4(input.pos, 1.0f);
    if (gPbrFactors.w > 0.5f)
    {
        float4x4 skinMat = ComputeSkinMatrix(input.joints, input.weights);
        localPos = mul(localPos, skinMat);
    }
    float4 worldPos = mul(localPos, gWorld);
    return mul(worldPos, gLightViewProj);
}

// ============================================================
// MAIN PBR PASS
// ============================================================
VSOutput MainVS(VSInput input)
{
    VSOutput o;
    float4 localPos = float4(input.pos, 1.0f);
    float3 localNorm = input.normal;
    float3 localTang = input.tangent.xyz;

    if (gPbrFactors.w > 0.5f)
    {
        float4x4 skinMat = ComputeSkinMatrix(input.joints, input.weights);
        localPos = mul(localPos, skinMat);
        localNorm = mul(localNorm, (float3x3)skinMat);
        localTang = mul(localTang, (float3x3)skinMat);
    }

    float4 worldPos = mul(localPos, gWorld);
    o.worldPos = worldPos.xyz;
    o.posH = mul(worldPos, gViewProj);
    o.worldNorm = normalize(mul(localNorm, (float3x3)gNormalMatrix));
    o.worldTang = float4(normalize(mul(localTang, (float3x3)gWorld)), input.tangent.w);
    o.uv = input.uv * gTexFlags.z;

    // Slight normal offset for clean shadow mapping without acne
    float4 shadowWorld = float4(worldPos.xyz + o.worldNorm * 0.04f, 1.0f);
    o.shadowPos = mul(shadowWorld, gLightViewProj);
    return o;
}

static const float PI = 3.14159265359f;

float2 DirToEquirectUV(float3 dir)
{
    float3 d = normalize(dir);
    float u = atan2(d.z, d.x) / (2.0f * PI) + 0.5f;
    float v = 0.5f - asin(clamp(d.y, -1.0f, 1.0f)) / PI;
    return float2(u, v);
}

float DistributionGGX(float NdotH, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float denom = (NdotH * NdotH) * (a2 - 1.0f) + 1.0f;
    return a2 / max(PI * denom * denom, 0.0001f);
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

float SampleShadowPCF(float4 shadowPos)
{
    float3 proj = shadowPos.xyz / max(shadowPos.w, 0.0001f);
    float2 uv = float2(proj.x * 0.5f + 0.5f, -proj.y * 0.5f + 0.5f);
    if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f || proj.z > 1.0f)
        return 1.0f;

    float depth = proj.z - 0.0008f;
    float texel = 1.0f / 2048.0f;
    float shadow = 0.0f;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            shadow += gShadowMap.SampleCmpLevelZero(gShadowSampler, uv + float2(x, y) * texel, depth);
        }
    }
    return shadow / 9.0f;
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

float4 MainPS(VSOutput input) : SV_TARGET
{
    // Albedo (convert sRGB texture to linear)
    float4 albedoSample = float4(1, 1, 1, 1);
    if (gTexFlags.x > 0.5f)
    {
        albedoSample = gBaseColorTex.Sample(gLinearWrap, input.uv);
        albedoSample.rgb = pow(max(albedoSample.rgb, 0.0001f), 2.2f);
    }
    float3 albedo = albedoSample.rgb * gBaseColorFactor.rgb;
    float alpha = albedoSample.a * gBaseColorFactor.a;
    if (alpha < 0.1f) discard;

    // Metallic & Roughness
    float metallic = saturate(gPbrFactors.x);
    float roughness = clamp(gPbrFactors.y, 0.06f, 0.98f);
    if (gTexFlags.y > 0.5f)
    {
        float4 mr = gRoughTex.Sample(gLinearWrap, input.uv);
        // Supports both glTF packed G=roughness/B=metallic and PolyHaven greyscale roughness
        roughness = clamp(mr.g * gPbrFactors.y, 0.06f, 0.98f);
        if (gPbrFactors.x > 0.01f)
            metallic = saturate(mr.b * gPbrFactors.x);
    }

    // Normal mapping (DirectX tangent-space nor_dx)
    float3 N = normalize(input.worldNorm);
    if (gPbrFactors.z > 0.5f && dot(input.worldTang.xyz, input.worldTang.xyz) > 0.001f)
    {
        float3 T = normalize(input.worldTang.xyz - dot(input.worldTang.xyz, N) * N);
        float3 B = cross(N, T) * (input.worldTang.w < 0.0f ? -1.0f : 1.0f);
        float3 mapN = gNormalTex.Sample(gLinearWrap, input.uv).xyz * 2.0f - 1.0f;
        // glTF normal maps are OpenGL convention (Y-up); Poly Haven *_nor.jpg are DirectX convention (Y-down)
        if (gExtraFlags.x > 0.5f) mapN.y = -mapN.y;
        N = normalize(T * mapN.x + B * mapN.y + N * mapN.z);
    }

    float3 V = normalize(gCameraPos.xyz - input.worldPos);
    float3 L = normalize(gSunDir.xyz);
    float3 H = normalize(V + L);

    float NdotV = max(dot(N, V), 0.001f);
    float NdotL = max(dot(N, L), 0.0f);
    float NdotH = max(dot(N, H), 0.0f);

    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), albedo, metallic);

    // Cook-Torrance GGX direct sun lighting
    float D = DistributionGGX(NdotH, roughness);
    float G = GeometrySmith(NdotV, NdotL, roughness);
    float3 F = FresnelSchlick(max(dot(H, V), 0.0f), F0);

    float3 numerator = D * G * F;
    float denom = max(4.0f * NdotV * NdotL, 0.001f);
    float3 specular = numerator / denom;

    float3 kS = F;
    float3 kD = (1.0f - kS) * (1.0f - metallic);

    float shadow = SampleShadowPCF(input.shadowPos);
    float3 radiance = gSunColor.rgb * gSunDir.w;
    float3 Lo = (kD * albedo / PI + specular) * radiance * NdotL * shadow;

    // Equirectangular Sky IBL + Hemisphere Ambient
    float3 R = reflect(-V, N);
    float mipLevel = roughness * 6.0f;
    float3 skySpec = pow(max(gSkyEquirect.SampleLevel(gLinearClamp, DirToEquirectUV(R), mipLevel).rgb, 0.0001f), 2.2f);
    float3 skyDiff = pow(max(gSkyEquirect.SampleLevel(gLinearClamp, DirToEquirectUV(N), 5.0f).rgb, 0.0001f), 2.2f);
    float3 groundBounce = float3(0.14f, 0.13f, 0.11f);
    float3 hemiIrradiance = lerp(groundBounce, skyDiff * 1.15f, N.y * 0.5f + 0.5f);

    float3 F_ibl = FresnelSchlick(NdotV, F0);
    float3 kD_ibl = (1.0f - F_ibl) * (1.0f - metallic);
    float3 ambient = (kD_ibl * albedo * hemiIrradiance * 0.65f) + (F_ibl * skySpec * (1.0f - roughness * 0.7f) * 0.65f);

    float3 color = ambient + Lo + albedo * gTexFlags.w;

    // Atmospheric distance fog
    float dist = length(gCameraPos.xyz - input.worldPos);
    float fogFactor = 1.0f - exp(-max(dist - gFogColor.w, 0.0f) * gSunColor.w);
    fogFactor = saturate(fogFactor * 0.85f);
    color = lerp(color, gFogColor.rgb, fogFactor);

    // ACES filmic tone mapping + sRGB gamma
    color = ACESFilm(color * 1.05f);
    color = pow(max(color, 0.0001f), 1.0f / 2.2f);
    return float4(color, 1.0f);
}

// ============================================================
// SKYBOX PASS
// ============================================================
struct SkyVSOut
{
    float4 posH : SV_POSITION;
    float3 dir  : TEXCOORD0;
};

SkyVSOut SkyVS(uint vid : SV_VertexID)
{
    // Fullscreen triangle
    float2 pos[3] = { float2(-1, -1), float2(-1, 3), float2(3, -1) };
    SkyVSOut o;
    o.posH = float4(pos[vid], 0.99999f, 1.0f);

    // Reconstruct world-space view ray from clip coordinates
    float4 clipNear = float4(pos[vid], 1.0f, 1.0f);
    // Use view rotation (transpose of upper 3x3) and projection fov
    float aspect = gProj._22 / max(gProj._11, 0.0001f);
    float tanHalfFov = 1.0f / max(gProj._22, 0.0001f);
    float3 viewRay = normalize(float3(pos[vid].x * aspect * tanHalfFov, pos[vid].y * tanHalfFov, 1.0f));
    float3x3 invViewRot = transpose((float3x3)gView);
    o.dir = normalize(mul(viewRay, invViewRot));
    return o;
}

float4 SkyPS(SkyVSOut input) : SV_TARGET
{
    float3 sky = pow(max(gSkyEquirect.Sample(gLinearClamp, DirToEquirectUV(input.dir)).rgb, 0.0001f), 2.2f);
    sky = ACESFilm(sky * 1.1f);
    sky = pow(max(sky, 0.0001f), 1.0f / 2.2f);
    return float4(sky, 1.0f);
}
