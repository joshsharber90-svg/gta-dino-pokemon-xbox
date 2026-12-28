// Native DirectX 11 Cinema-Grade PBR + 2-Cascade CSM + Procedural Architecture + Organic Dino Skin + Volumetric Sky
// Outputs linear HDR color (tone mapping, bloom, vignette, and single sRGB gamma happen in post.hlsl).

cbuffer FrameCB : register(b0)
{
    row_major float4x4 gView;
    row_major float4x4 gProj;
    row_major float4x4 gViewProj;
    row_major float4x4 gLightViewProjNear;
    row_major float4x4 gLightViewProjFar;
    float4   gCameraPos;     // xyz = pos, w = time
    float4   gSunDir;        // xyz = dir TO sun, w = sunIntensity
    float4   gSunColor;      // rgb = color, w = fog density
    float4   gFogColor;      // rgb = color, w = fog start
    float4   gSkyParams;     // x = dayFactor, y = cascadeSplitDist, z = ambientIntensity, w = nightLampBoost
    float4   gWeatherParams; // x = sunsetW, y = wetness, z = overcast, w = lightningFlash
    float4   gDynLightPosRad[24]; // xyz = world pos, w = radius (sirens, headlights, brake lights, muzzle flashes & explosions)
    float4   gDynLightCol[24];    // rgb = linear HDR color, w = intensity
};

cbuffer ObjectCB : register(b1)
{
    row_major float4x4 gWorld;
    row_major float4x4 gNormalMatrix;
    float4   gBaseColorFactor;
    float4   gPbrFactors;  // x = metallic, y = roughness, z = hasNormalMap, w = isSkinned
    float4   gTexFlags;    // x = hasBaseColorTex, y = hasRoughTex, z = uvScale, w = emissiveBoost
    float4   gExtraFlags;  // x = normalFlipY, y = surfaceType (0=Std,1=Glass,2=Water,3=DinoSkin,4=SatGround,5=Facade,6=Road), z = alphaCutoff, w = nightEmissive
};

cbuffer BoneCB : register(b2)
{
    row_major float4x4 gBones[96];
};

cbuffer CarDamageCB : register(b3)
{
    float4 gCarImpactPosRad[8];   // xyz = local pos, w = radius
    float4 gCarImpactDirDepth[8]; // xyz = local inward dir, w = depth
    float4 gCarDamageFlags;       // x = impactCount, y = charredWreck (0..1), z = halfW, w = halfL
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
    float  dentAmount    : TEXCOORD6;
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
        float  wSum = 0.0f;

        [unroll]
        for (int i = 0; i < 4; ++i)
        {
            float w = max(input.weights[i], 0.0f);
            if (w > 0.0001f)
            {
                uint idx = min(input.joints[i], 95u);
                row_major float4x4 m = gBones[idx];
                skinnedPos += mul(p, m) * w;
                skinnedN   += mul(n, (float3x3)m) * w;
                skinnedT   += mul(t, (float3x3)m) * w;
                wSum += w;
            }
        }
        // v4.3.0: Normalize weight sum & guard against zero-weight vertices collapsing to origin
        if (wSum > 0.001f)
        {
            float invW = 1.0f / wSum;
            localPos  = skinnedPos.xyz * invW;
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
    else
    {
        localPos  = input.pos;
        localNorm = input.normal;
        localTan  = input.tangent.xyz;
    }
}


void ApplyCarCrumple(inout float3 localPos, inout float3 localNorm, out float outDent)
{
    outDent = 0.0f;
    int count = (int)gCarDamageFlags.x;
    if (count <= 0) return;

    float halfW = max(gCarDamageFlags.z, 0.75f);
    float halfL = max(gCarDamageFlags.w, 1.80f);

    // Realistic crumple-zone stiffness: front/rear hood & bumpers crumple deeply (1.25x),
    // doors/fenders crumple moderately (0.95x), reinforced A/B/C cabin pillars & roof resist (0.45x)!
    float absZ = abs(localPos.z) / halfL;
    float stiff = (absZ > 0.56f) ? 1.25f : ((localPos.y > 1.05f) ? 0.45f : 0.95f);

    float3 totalDisp = float3(0.0f, 0.0f, 0.0f);
    float3 nrmBend   = float3(0.0f, 0.0f, 0.0f);

    [loop]
    for (int i = 0; i < count && i < 8; ++i)
    {
        float3 impPos = gCarImpactPosRad[i].xyz;
        float  rad    = max(gCarImpactPosRad[i].w, 0.25f);
        float3 impDir = gCarImpactDirDepth[i].xyz;
        float  depth  = gCarImpactDirDepth[i].w;

        float3 delta = localPos - impPos;
        float  dist  = length(delta);
        if (dist < rad)
        {
            float falloff = pow(saturate(1.0f - dist / rad), 1.6f);
            // High-frequency sheet-metal buckle/wrinkle crease along the dent edge!
            float crease = sin(localPos.x * 19.0f + localPos.z * 17.0f + i * 2.3f) * cos(localPos.y * 23.0f - localPos.z * 13.0f);
            float dispMag = falloff * depth * stiff;
            totalDisp += impDir * dispMag + localNorm * (crease * dispMag * 0.14f);

            // Perturb vertex normal radially around the dent bowl so lighting catches every real crease!
            float3 radial = (dist > 0.001f) ? (delta / dist) : float3(0.0f, 1.0f, 0.0f);
            nrmBend += (radial * (1.0f - falloff) - impDir * 0.35f) * (falloff * depth * 1.4f);
            outDent = max(outDent, saturate(falloff * depth * 2.2f));
        }
    }

    // Clamp displacement safely so vertices never invert through the opposite side of the car!
    float dispLen = length(totalDisp);
    float maxSafe = min(halfW * 1.05f, 1.00f); // v3.0 physics: allow real 50+ mph crush (~1.0 m) instead of 0.55 m cap
    if (dispLen > maxSafe) totalDisp *= (maxSafe / dispLen);
    localPos += totalDisp;
    localPos.y = max(localPos.y, 0.10f); // never push sheet metal below the ground
    localNorm = normalize(localNorm + nrmBend);
}

void ApplyFoliageWind(inout float4 worldP)
{
    // Subtle organic breeze on alpha-cutout tree leaf cards (keeps trunks anchored)
    if (gExtraFlags.z > 0.01f && worldP.y > 1.25f)
    {
        float t = gCameraPos.w;
        float h = saturate((worldP.y - 1.25f) * 0.16f);
        float sway = sin(t * 1.65f + worldP.x * 0.37f + worldP.z * 0.29f) * 0.065f * h;
        float gust = cos(t * 2.40f + worldP.z * 0.43f - worldP.x * 0.21f) * 0.035f * h;
        worldP.x += sway;
        worldP.z += gust;
    }
}

VSOutput MainVS(VSInput input)
{
    VSOutput o;
    float3 lp, ln, lt;
    ApplySkinning(input, lp, ln, lt);
    float dentAmt = 0.0f;
    ApplyCarCrumple(lp, ln, dentAmt);
    o.dentAmount = dentAmt;

    float4 worldP = mul(float4(lp, 1.0f), gWorld);
    ApplyFoliageWind(worldP);
    o.worldPos      = worldP.xyz;
    o.posH          = mul(worldP, gViewProj);
    o.worldNormal   = normalize(mul(ln, (float3x3)gNormalMatrix));
    o.worldTangent  = float4(normalize(mul(lt, (float3x3)gWorld)), input.tangent.w);
    o.uv            = input.uv * abs(gTexFlags.z); // negative uvScale marks grass
    o.shadowPosNear = mul(float4(worldP.xyz + o.worldNormal * 0.025f, 1.0f), gLightViewProjNear);
    o.shadowPosFar  = mul(float4(worldP.xyz + o.worldNormal * 0.060f, 1.0f), gLightViewProjFar);
    return o;
}

struct ShadowVSOut
{
    float4 posH : SV_POSITION;
    float2 uv   : TEXCOORD0;
};

ShadowVSOut ShadowVS(VSInput input)
{
    ShadowVSOut o;
    float3 lp, ln, lt;
    ApplySkinning(input, lp, ln, lt);
    float dummyDent = 0.0f;
    ApplyCarCrumple(lp, ln, dummyDent);
    float4 worldP = mul(float4(lp, 1.0f), gWorld);
    ApplyFoliageWind(worldP);
    o.posH = mul(worldP, gLightViewProjNear);
    o.uv   = input.uv * abs(gTexFlags.z);
    return o;
}

void ShadowPS(ShadowVSOut input)
{
    // Alpha-tested leaf shadow cutouts so street trees cast crisp dappled shadows on sidewalks!
    if (gExtraFlags.z > 0.01f)
    {
        float a = gBaseColorFactor.a;
        if (gTexFlags.x > 0.5f)
            a *= gBaseColorTex.Sample(gLinearWrap, input.uv).a;
        if (a < gExtraFlags.z)
            discard;
    }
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

    float bias = max(0.0016f * (1.0f - NdotL), 0.00045f) * biasScale;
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

float FbmClouds(float2 p)
{
    float v = 0.0f;
    float a = 0.52f;
    float2x2 rot = float2x2(0.80f, -0.60f, 0.60f, 0.80f);
    [unroll]
    for (int i = 0; i < 4; ++i)
    {
        v += a * ValueNoise2D(p);
        p = mul(p, rot) * 2.06f + float2(11.3f, 7.1f);
        a *= 0.48f;
    }
    return v;
}

float3 SampleSkyColor(float3 dir)
{
    float3 d = normalize(dir);
    float dayF = saturate(gSkyParams.x);
    float yUp = saturate(d.y);
    float3 rawSky = pow(max(gSkyEquirect.Sample(gLinearClamp, DirToEquirectUV(d)).rgb, 0.0001f), 2.2f);

    // v4.1.0: True Rayleigh atmospheric zenith-to-horizon gradient + warm Oklahoma horizon haze
    float3 dayZenith  = float3(0.085f, 0.235f, 0.58f);
    float3 dayMid     = float3(0.28f,  0.50f,  0.80f);
    float3 dayHorizon = float3(0.68f,  0.78f,  0.89f);
    float3 physDay = lerp(dayHorizon, lerp(dayMid, dayZenith, pow(yUp, 0.72f)), pow(yUp, 0.38f));
    float3 sunD = normalize(gSunDir.xyz);
    float sunCos = saturate(dot(d, sunD));
    float mieHalo = pow(sunCos, 8.0f) * 0.38f + pow(sunCos, 96.0f) * 1.15f + smoothstep(0.9992f, 0.99985f, sunCos) * 4.5f;
    float horizonHaze = pow(1.0f - yUp, 4.2f);
    float3 dayCol = lerp(physDay, rawSky * float3(0.92f, 0.96f, 1.04f), 0.26f);
    dayCol += float3(1.0f, 0.88f, 0.68f) * mieHalo * dayF;
    dayCol = lerp(dayCol, float3(0.82f, 0.80f, 0.76f), horizonHaze * 0.32f * dayF);

    // v4.1.0: Layered procedural cumulus/cirrus clouds (dramatic GTA 6 sunlit aerial atmosphere)
    if (d.y > 0.02f)
    {
        float2 cloudUV = d.xz / (d.y + 0.22f);
        float tDrift = gCameraPos.w * 0.0045f;
        float cBase   = FbmClouds(cloudUV * 0.42f + float2(tDrift, tDrift * 0.32f));
        float cBillow = FbmClouds(cloudUV * 1.18f - float2(tDrift * 0.65f, -tDrift * 0.45f));
        float cCirrus = FbmClouds(cloudUV * 2.40f + float2(tDrift * 1.1f, -tDrift * 0.2f));
        float horizonFade = smoothstep(0.02f, 0.16f, d.y);
        float cloudCov = smoothstep(0.40f, 0.70f, cBase * 0.66f + cBillow * 0.34f) * horizonFade;
        float cirrusCov  = smoothstep(0.56f, 0.82f, cCirrus) * horizonFade * 0.36f;
        float sunSilver  = pow(sunCos, 6.0f) * 0.42f + pow(sunCos, 24.0f) * 0.35f;
        float cloudLit   = saturate(0.58f + 0.38f * sunCos + (cBillow - 0.48f) * 0.55f);
        float3 cloudShadow = float3(0.52f, 0.60f, 0.72f);
        float3 cloudCrest  = float3(1.12f, 1.04f, 0.94f) + float3(0.22f, 0.15f, 0.06f) * sunSilver;
        float3 cloudDayCol = lerp(cloudShadow, cloudCrest, cloudLit);
        dayCol = lerp(dayCol, float3(0.95f, 0.97f, 1.02f), cirrusCov);
        dayCol = lerp(dayCol, cloudDayCol, cloudCov * 0.86f);
    }

    float3 sunsetTint = float3(1.24f, 0.66f, 0.40f);
    float sunsetWeight = saturate(gWeatherParams.x) * 0.72f;
    dayCol = lerp(dayCol, dayCol * sunsetTint, sunsetWeight);

    float3 nightZenith  = float3(0.010f, 0.018f, 0.048f);
    float3 nightHorizon = float3(0.040f, 0.052f, 0.088f);
    float3 nightCol = lerp(nightHorizon, nightZenith, pow(yUp, 0.62f)) + rawSky * 0.035f;
    if (d.y > 0.08f && dayF < 0.45f)
    {
        float2 starCell = floor((d.xz / (d.y + 0.25f)) * 145.0f);
        float sh = Hash21(starCell);
        float star = smoothstep(0.992f, 0.999f, sh) * smoothstep(0.08f, 0.35f, d.y) * (1.0f - dayF * 2.0f);
        nightCol += float3(0.85f, 0.90f, 1.0f) * star * 0.85f;
    }
    return lerp(nightCol, dayCol, dayF);
}

// v3.5.0: Multi-Band Split-Sum Environment Cubemap IBL (Sky Dome + OKC City Skyline Horizon + Ground Bounce)
float3 EnvBRDFApprox(float3 F0, float roughness, float NdotV)
{
    const float4 c0 = float4(-1.0f, -0.0275f, -0.572f, 0.022f);
    const float4 c1 = float4( 1.0f,  0.0425f,  1.040f, -0.040f);
    float4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28f * NdotV)) * r.x + r.y;
    float2 AB = float2(-1.04f, 1.04f) * a004 + r.zw;
    return F0 * AB.x + AB.y;
}

float3 SampleEnvIBL(float3 R, float roughness, float dayF)
{
    float3 d = normalize(R);
    float3 sharpSky = SampleSkyColor(d);
    // Roughness-prefiltered broad sky/horizon/ground bands
    float3 zenithCol  = lerp(float3(0.10f, 0.14f, 0.24f), float3(0.32f, 0.56f, 0.94f), dayF);
    float3 horizonCol = lerp(float3(0.24f, 0.22f, 0.26f), float3(0.76f, 0.80f, 0.86f), dayF);
    float3 cityBounce = lerp(float3(0.30f, 0.22f, 0.14f), float3(0.46f, 0.42f, 0.37f), dayF);
    float3 groundCol  = lerp(float3(0.08f, 0.08f, 0.10f), float3(0.24f, 0.21f, 0.18f), dayF);

    // Subtle OKC urban skyline silhouette reflection band near horizon (-0.06..0.18)
    float az = atan2(d.z, d.x);
    float skylineH = 0.04f + 0.09f * saturate(sin(az * 7.0f) * 0.5f + 0.5f) * saturate(cos(az * 13.0f + 1.1f) * 0.5f + 0.5f);
    float inSkyline = smoothstep(skylineH + 0.05f, skylineH - 0.02f, d.y) * smoothstep(-0.08f, 0.01f, d.y);

    float3 smoothEnv = (d.y >= 0.0f)
        ? lerp(horizonCol, zenithCol, pow(saturate(d.y), 0.65f))
        : lerp(horizonCol * 0.72f, groundCol, pow(saturate(-d.y), 0.55f));
    smoothEnv = lerp(smoothEnv, cityBounce, inSkyline * 0.58f);

    // Blend sharp equirectangular sky dome with prefiltered rough environment
    float roughBlend = saturate(roughness * roughness * 1.15f);
    float3 env = lerp(lerp(sharpSky, cityBounce, inSkyline * 0.42f), smoothEnv, roughBlend);
    // Warm OKC sun specular lobe on glossy surfaces
    float sunSpec = pow(max(dot(d, normalize(gSunDir.xyz)), 0.0f), lerp(64.0f, 6.0f, roughness));
    env += gSunColor.rgb * sunSpec * dayF * (0.28f * (1.0f - roughness * 0.75f));
    return env;
}

// v3.5.0: True 3D Raycast Interior-Mapping Room Shader (Office / Apartment / Suite Parallax Box)
float3 TraceInteriorRoom(float2 paneUV, float3 V, float3 wallN, float cellHash, float cellHash2, float nightF, float blindDrop, out float roomEmissive, out float3 roomEmissiveCol)
{
    float3 wallTan = (abs(wallN.x) > 0.5f) ? float3(0.0f, 0.0f, (wallN.x > 0.0f ? 1.0f : -1.0f))
                                            : float3((wallN.z > 0.0f ? -1.0f : 1.0f), 0.0f, 0.0f);
    // View ray going INTO the room behind the glass
    float3 rayDir = -V;
    float3 vLocal = float3(dot(rayDir, wallTan), rayDir.y, max(abs(dot(rayDir, wallN)), 0.16f));

    float roomDepth = 1.15f + 0.55f * cellHash2;
    float2 tSide = (step(0.0f, vLocal.xy) - paneUV) / (vLocal.xy + float2(1e-4f, 1e-4f));
    float  tBack = roomDepth / vLocal.z;
    float  tHit  = min(min(tSide.x, tSide.y), tBack);
    float2 hitUV = saturate(paneUV + vLocal.xy * tHit);
    float  depthFrac = saturate((vLocal.z * tHit) / roomDepth);

    // Architectural interior palette (warm plaster, cool corporate drywall, wood trim, slate accent)
    float3 wallPalette = (cellHash < 0.35f) ? float3(0.46f, 0.41f, 0.35f)
                       : (cellHash < 0.70f) ? float3(0.38f, 0.42f, 0.46f)
                                            : float3(0.44f, 0.38f, 0.32f);
    float3 ceilCol  = float3(0.62f, 0.61f, 0.58f);
    float3 floorCol = lerp(float3(0.18f, 0.15f, 0.12f), float3(0.24f, 0.23f, 0.22f), cellHash2);

    float3 roomCol = wallPalette;
    float ceilFixture = 0.0f;
    if (tHit >= tBack - 0.008f)
    {
        // Back wall with subtle baseboard, framed wall art / shelving, and soft depth falloff
        float baseboard = smoothstep(0.08f, 0.12f, hitUV.y);
        float artFrame  = step(0.26f, hitUV.x) * step(hitUV.x, 0.74f) * step(0.44f, hitUV.y) * step(hitUV.y, 0.76f);
        float shelfBand = smoothstep(0.45f, 0.52f, frac(hitUV.y * 4.0f));
        roomCol = wallPalette * (0.62f + 0.38f * baseboard) * (0.86f + 0.14f * shelfBand);
        roomCol = lerp(roomCol, wallPalette * 0.58f + float3(0.08f, 0.07f, 0.06f), artFrame * step(0.45f, cellHash2) * 0.55f);
    }
    else if (tSide.y < tSide.x)
    {
        if (vLocal.y > 0.0f)
        {
            // Ceiling with glowing recessed fluorescent / warm LED light fixture panels!
            float2 cUV = float2(hitUV.x, depthFrac);
            ceilFixture = step(0.22f, cUV.x) * step(cUV.x, 0.78f) * step(0.24f, cUV.y) * step(cUV.y, 0.76f);
            roomCol = lerp(ceilCol * 0.78f, float3(1.15f, 1.08f, 0.94f), ceilFixture);
        }
        else
        {
            // Wood/carpet floor with subtle desk shadow
            float deskShadow = smoothstep(0.18f, 0.55f, depthFrac);
            roomCol = floorCol * (0.72f + 0.28f * deskShadow);
        }
    }
    else
    {
        // Left / right side walls with subtle vertical trim and depth AO
        roomCol = wallPalette * (0.76f - 0.18f * depthFrac);
    }

    // Ambient depth darkening into room corners
    float cornerAO = 1.0f - 0.26f * depthFrac;
    roomCol *= cornerAO;

    // Venetian blinds in upper portion of pane
    float inBlind = step(blindDrop, paneUV.y);
    float slat = 0.5f + 0.5f * sin(paneUV.y * 92.0f);
    float3 blindCol = float3(0.28f, 0.29f, 0.30f) * (0.86f + 0.14f * slat);
    roomCol = lerp(roomCol, blindCol, inBlind * 0.62f);

    // v4.1.0: Photorealistic night skyline — ~25% of rooms lit with warm/cool variety, ~75% dark reflective glass!
    float litRoll = Hash21(float2(cellHash * 41.3f, cellHash2 * 17.9f));
    float roomLit = step(0.75f, litRoll);
    float dimRoom = step(0.66f, litRoll) * (1.0f - roomLit) * 0.24f;
    float3 warmTint = lerp(float3(1.00f, 0.78f, 0.48f), float3(0.78f, 0.88f, 1.00f), step(0.72f, cellHash2));
    float dayFill = 0.08f * (0.4f + 0.6f * roomLit) * (1.0f - inBlind * 0.55f);
    float nightGlow = nightF * (roomLit * (0.34f + 0.30f * cellHash + 0.32f * ceilFixture) + dimRoom) * (1.0f - inBlind * 0.48f);

    roomEmissive = dayFill + nightGlow;
    roomEmissiveCol = warmTint * (0.72f + 0.34f * ceilFixture);
    return roomCol;
}

float4 MainPS(VSOutput input) : SV_TARGET
{
    int surfType = (int)round(gExtraFlags.y); // 0=Std, 1=Glass, 2=Water, 3=DinoSkin, 4=SatGround, 5=Facade, 6=Road, 7=SoftParticle
    bool isGlass      = (surfType == 1);
    bool isWaterSurf  = (surfType == 2);
    bool isDinoSkin   = (surfType == 3);
    bool isSatGround  = (surfType == 4);
    bool isFacade     = (surfType == 5);
    bool isRoadSurf   = (surfType == 6);
    bool isSoftPart   = (surfType == 7);

    float4 baseSample = float4(1.0f, 1.0f, 1.0f, 1.0f);
    if (gTexFlags.x > 0.5f)
    {
        baseSample = gBaseColorTex.Sample(gLinearWrap, input.uv);
        baseSample.rgb = pow(max(baseSample.rgb, 0.0001f), 2.2f);
        if (gTexFlags.z < 0.0f)
        {
            // Grass: break up repeating tile with rotated second sample + macro variation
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
    if (isSoftPart)
    {
        if (baseCol.a < 0.008f) discard;
        // Soft billowing smoke/fire/dust billboard or radial ground contact shadow
        float dayF = gSkyParams.x;
        float3 lit = baseCol.rgb * lerp(float3(0.32f, 0.36f, 0.44f), float3(1.06f, 1.04f, 1.00f), dayF)
                   + baseCol.rgb * gTexFlags.w;
        float fogF = saturate((1.0f - exp(-max(length(gCameraPos.xyz - input.worldPos) - gFogColor.w, 0.0f) * gSunColor.w)) * 0.30f);
        lit = lerp(lit, gFogColor.rgb, fogF);
        return float4(max(lit, 0.0f), saturate(baseCol.a));
    }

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
    float3 V = camVec / max(camDist, 0.0001f);

    float detailFade = saturate(1.0f - (camDist - 22.0f) / 68.0f);
    float extraEmissive = 0.0f;
    float3 extraEmissiveCol = float3(1.0f, 0.85f, 0.58f);

    // =========================================================================
    // 1. EXPLICIT ANIMATED WATER SHADER (ONLY on StaticMatBucket::Water — NEVER on roads!)
    // =========================================================================
    if (isWaterSurf)
    {
        float2 wp = input.worldPos.xz;
        float t = gCameraPos.w;
        float2 w1 = wp * 0.65f + float2(t * 0.35f, t * 0.22f);
        float2 w2 = wp * 1.45f + float2(-t * 0.28f, t * 0.41f);
        float2 w3 = wp * 3.10f + float2(t * 0.55f, -t * 0.48f);
        float h1 = sin(w1.x * 2.1f + cos(w1.y * 1.9f)) * 0.5f + cos(w2.x * 1.7f - w2.y * 2.3f) * 0.35f;
        float h2 = (ValueNoise2D(w3) - 0.5f) * 0.65f;
        float wx = cos(w1.x * 2.1f) * 0.22f - sin(w2.x * 1.7f) * 0.16f + h2 * 0.22f;
        float wz = -sin(w1.y * 1.9f) * 0.22f + cos(w2.y * 2.3f) * 0.16f + (ValueNoise2D(w3 + float2(1.7f, 0.9f)) - 0.5f) * 0.22f;
        N = normalize(float3(wx, 1.0f, wz));
        float fresW = pow(saturate(1.0f - max(dot(N, V), 0.0f)), 4.0f);
        float3 deepWater   = float3(0.015f, 0.075f, 0.125f);
        float3 shallowTeal = float3(0.035f, 0.165f, 0.205f);
        albedo = lerp(deepWater, shallowTeal, saturate(0.45f + h1 * 0.35f));
        metallic = 0.04f;
        roughness = 0.06f + saturate(abs(h2)) * 0.06f;
        albedo = lerp(albedo, SampleSkyColor(reflect(-V, N)) * 0.38f, fresW * 0.42f);
    }
    // =========================================================================
    // 2. ORGANIC PBR DINOSAUR SKIN, SCALES & WING MEMBRANE SHADER
    // =========================================================================
    else if (isDinoSkin)
    {
        float3 wp3 = input.worldPos;
        // v2.5 Ultra-Detailed High-Res 3D Cellular Voronoi Reptilian Scales + Pebble Micro-Bumps + Skin Wrinkles
        float3 p3 = wp3 * 14.5f;
        float3 cBase = floor(p3), f3 = frac(p3);
        float d1 = 8.0f, d2 = 8.0f;
        [unroll] for (int ix = -1; ix <= 1; ++ix)
        {
            [unroll] for (int iz = -1; iz <= 1; ++iz)
            {
                float3 nOff = float3(ix, 0.0f, iz);
                float3 cId  = cBase + nOff;
                float hA = frac(sin(dot(cId, float3(127.1f, 311.7f, 74.7f))) * 43758.5453f);
                float hB = frac(sin(dot(cId, float3(269.5f, 183.3f, 246.1f))) * 43758.5453f);
                float3 pt = nOff + float3(0.2f + 0.6f * hA, 0.5f, 0.2f + 0.6f * hB) - f3;
                float dd = dot(pt, pt);
                if (dd < d1) { d2 = d1; d1 = dd; }
                else if (dd < d2) { d2 = dd; }
            }
        }
        float vorScale   = saturate((sqrt(d2) - sqrt(d1)) * 4.2f);
        float2 sp        = float2(wp3.x * 11.5f + wp3.z * 8.2f, wp3.y * 13.0f - wp3.z * 6.4f);
        float scaleLarge = vorScale * 0.72f + ValueNoise2D(sp * 0.9f) * 0.28f;
        float scaleFine  = ValueNoise2D(sp * 4.2f) * 0.65f + vorScale * 0.35f;
        float scaleMicro = ValueNoise2D(sp * 14.0f);
        float mottling   = ValueNoise2D(wp3.xz * 2.1f + wp3.y * 1.6f) * 0.6f + (0.5f + 0.5f * sin(wp3.x * 2.8f + wp3.z * 2.2f)) * 0.4f;

        // Rich organic skin tonal depth: darker dorsal ridges, warmer earthy underbelly, subtle scale mottling
        float underbelly = smoothstep(0.15f, -0.65f, input.worldNormal.y);
        float dorsal     = smoothstep(0.25f, 0.90f, input.worldNormal.y);
        float3 darkRidge = albedo * float3(0.66f, 0.68f, 0.64f);
        float3 warmBelly = albedo * float3(1.16f, 1.10f, 0.94f) + float3(0.025f, 0.020f, 0.012f);
        albedo = lerp(albedo, darkRidge, dorsal * 0.38f);
        albedo = lerp(albedo, warmBelly, underbelly * 0.42f);
        albedo *= 0.86f + 0.28f * (mottling * 0.55f + scaleLarge * 0.30f + scaleFine * 0.15f);
        // Lift pitch-black skins (T-Rex, Pteranodon) so sculpted scales read at dusk/night, and de-gloss.
        albedo = albedo * 1.38f + float3(0.035f, 0.030f, 0.024f);

        // Procedural reptilian scale normal bump
        float sx = (ValueNoise2D(sp * 3.6f + float2(0.12f, 0.0f)) - scaleFine) * 1.35f
                 + (ValueNoise2D(sp * 11.0f + float2(0.08f, 0.0f)) - scaleMicro) * 0.65f;
        float sy = (ValueNoise2D(sp * 3.6f + float2(0.0f, 0.12f)) - scaleFine) * 1.35f
                 + (ValueNoise2D(sp * 11.0f + float2(0.0f, 0.08f)) - scaleMicro) * 0.65f;
        float bumpFade = saturate(1.0f - (camDist - 12.0f) / 55.0f);
        N = normalize(N + float3(sx, sy * 0.5f, -sx * 0.6f) * (0.28f * bumpFade));
        roughness = clamp(0.62f + (1.0f - scaleFine) * 0.22f - dorsal * 0.04f, 0.55f, 0.92f);
        // v4.4.0 Jurassic Park/World hide: authored normal-map scale relief drives a wetter, tighter specular
        // (artist normal texture, not a new procedural pattern). Grooves stay rougher; scale crowns get a damp sheen.
        if (gPbrFactors.z > 0.5f)
        {
            float3 nTex = gNormalTex.Sample(gLinearWrap, input.uv).xyz * 2.0f - 1.0f;
            float relief = saturate(length(nTex.xy) * 1.6f);
            roughness = clamp(lerp(roughness, 0.40f + relief * 0.34f, 0.55f), 0.36f, 0.90f);
        }
        metallic = 0.02f;
    }
    // =========================================================================
    // 3. CRISP ROAD ASPHALT & SATELLITE GROUND MICRO-DETAIL (ZERO CYAN!)
    // =========================================================================
    else if ((isSatGround || isRoadSurf) && input.worldNormal.y > 0.80f)
    {
        float2 wp = input.worldPos.xz;
        float nHuge  = ValueNoise2D(wp * 0.018f);
        float nBlock = ValueNoise2D(wp * 0.075f + float2(7.3f, 3.1f));
        float nMacro = ValueNoise2D(wp * 0.36f);
        // v4.1.0: Multi-scale macro variation breaks up repeating tile grids from Pteranodon altitude
        albedo *= (0.86f + 0.22f * nHuge + 0.12f * (nBlock - 0.5f));
        float nMid   = ValueNoise2D(wp * 2.8f);
        float nFine  = ValueNoise2D(wp * 14.0f);
        float nMicro = ValueNoise2D(wp * 38.0f);
        bool isGrass = (!isRoadSurf) && (albedo.g > albedo.r * 1.15f && albedo.g > albedo.b * 1.15f);
        float lum = dot(albedo, float3(0.299f, 0.587f, 0.114f));

        if (isGrass)
        {
            float blades = saturate(nFine * 0.55f + nMicro * 0.45f);
            float patch  = (nMacro - 0.5f) * 0.22f + (nMid - 0.5f) * 0.12f;
            float3 lushTip  = albedo * float3(1.14f, 1.22f, 0.86f);
            float3 soilRoot = albedo * float3(0.56f, 0.54f, 0.38f);
            albedo = lerp(albedo, lerp(soilRoot, lushTip, blades) * (1.0f + patch), detailFade * 0.85f);
            float gx = (ValueNoise2D(wp * 18.0f + float2(0.15f, 0.0f)) - nFine) * 1.3f;
            float gz = (ValueNoise2D(wp * 18.0f + float2(0.0f, 0.15f)) - nFine) * 1.3f;
            N = normalize(N + float3(gx, 0.0f, gz) * detailFade * 0.38f);
            roughness = clamp(lerp(roughness, 0.62f + (1.0f - blades) * 0.30f, detailFade * 0.75f), 0.28f, 0.98f);
        }
        else if (isRoadSurf || lum < 0.16f)
        {
            // Neutralize any cool-blue JPEG cast into rich dark weathered charcoal asphalt
            float gray = dot(albedo, float3(0.32f, 0.52f, 0.16f));
            bool isYellowPaint = (albedo.r > albedo.b * 1.45f && albedo.g > albedo.b * 1.25f && lum > 0.10f);
            if (!isYellowPaint)
                albedo = lerp(albedo, float3(gray, gray, gray) * float3(0.84f, 0.84f, 0.86f), 0.72f);

            float agg = (nMicro - 0.5f) * 0.32f + (nFine - 0.5f) * 0.18f + (nMacro - 0.5f) * 0.12f;
            albedo = max(albedo * (1.0f + agg * detailFade), 0.006f);
            float ax = (ValueNoise2D(wp * 28.0f + float2(0.1f, 0.0f)) - nMicro) * 1.1f;
            float az = (ValueNoise2D(wp * 28.0f + float2(0.0f, 0.1f)) - nMicro) * 1.1f;
            N = normalize(N + float3(ax, 0.0f, az) * detailFade * 0.32f);
            roughness = clamp(lerp(roughness, 0.60f + nFine * 0.30f, detailFade * 0.80f), 0.38f, 0.96f);
        }
        else
        {
            // Warm weathered concrete sidewalks with crisp 2.0m expansion joints (no chalky glare!)
            albedo *= float3(0.82f, 0.81f, 0.78f);
            float2 joint = abs(frac(wp * 0.5f) - 0.5f);
            float seam = smoothstep(0.472f, 0.494f, max(joint.x, joint.y));
            float grain = (nFine - 0.5f) * 0.16f + (nMicro - 0.5f) * 0.12f + (nMacro - 0.5f) * 0.08f;
            albedo = max(albedo * (1.0f + grain * detailFade) * (1.0f - seam * 0.28f * detailFade), 0.01f);
            roughness = clamp(0.76f + (nFine - 0.5f) * 0.16f * detailFade, 0.45f, 0.96f);
        }
    }
    float glassPaneStrength = 0.0f; // > 0 ONLY on actual recessed window panes, NEVER on roofs or masonry!

    // =========================================================================
    // 4A. MATTE WEATHERED TAR-AND-GRAVEL / CONCRETE BUILDING ROOFTOPS (NEVER GLASS!)
    // =========================================================================
    if ((isFacade || isGlass) && input.worldNormal.y > 0.68f && input.worldPos.y > 3.5f)
    {
        float2 rp = input.worldPos.xz;
        float gMicro = ValueNoise2D(rp * 14.0f);
        float gFine  = ValueNoise2D(rp * 3.8f);
        float gMacro = ValueNoise2D(rp * 0.42f);
        float2 seamF = abs(frac(rp * 0.25f) - 0.5f);
        float tarSeam = smoothstep(0.47f, 0.495f, max(seamF.x, seamF.y));

        // Weathered gray/tan tar-and-gravel roof membrane — ZERO blue tint, ZERO mirror reflection!
        float3 tarBase   = float3(0.22f, 0.21f, 0.20f);
        float3 gravelTan = float3(0.33f, 0.31f, 0.28f);
        albedo = lerp(tarBase, gravelTan, saturate(0.35f + (gMacro - 0.5f) * 0.55f + (gFine - 0.5f) * 0.30f));
        albedo *= (0.90f + 0.20f * gMicro) * (1.0f - tarSeam * 0.26f);
        metallic  = 0.0f;
        roughness = clamp(0.89f + (gFine - 0.5f) * 0.08f, 0.88f, 0.98f);
        float rx = (ValueNoise2D(rp * 14.0f + float2(0.12f, 0.0f)) - gMicro) * 0.65f;
        float rz = (ValueNoise2D(rp * 14.0f + float2(0.0f, 0.12f)) - gMicro) * 0.65f;
        N = normalize(N + float3(rx, 0.0f, rz) * detailFade * 0.32f);
        glassPaneStrength = 0.0f;
    }
    // =========================================================================
    // 4B. MODERN GLASS TOWERS: BOLD SPANDRELS, VERTICAL MULLIONS & RECESSED BLINDS
    // =========================================================================
    else if (isGlass && abs(input.worldNormal.y) <= 0.68f)
    {
        float along = (abs(input.worldNormal.x) > 0.5f) ? input.worldPos.z : input.worldPos.x;
        float floorH = 3.8f;
        float bayW   = 2.6f;
        float fy = frac(input.worldPos.y / floorH);
        float fx = frac(along / bayW);
        float floorIdx = floor(input.worldPos.y / floorH);
        float bayIdx   = floor(along / bayW);
        float bldSeed  = floor(input.worldPos.x * 0.05f) * 19.3f + floor(input.worldPos.z * 0.05f) * 31.7f;

        bool isSpandrel = (fy < 0.26f || fy > 0.92f);
        bool isMullion  = (fx < 0.085f || fx > 0.915f);
        if (isSpandrel || isMullion)
        {
            // Dark anodized aluminum mullions & heavy horizontal structural floor-slab spandrel bands
            float frameNoise = ValueNoise2D(float2(along, input.worldPos.y) * 4.5f);
            float3 frameCol  = isSpandrel ? float3(0.11f, 0.12f, 0.14f) : float3(0.16f, 0.17f, 0.19f);
            albedo    = frameCol * (0.92f + 0.16f * frameNoise);
            metallic  = 0.52f;
            roughness = isSpandrel ? 0.52f : 0.40f;
            glassPaneStrength = 0.0f;
        }
        else
        {
            // v3.5.0: True 3D Raycast Interior-Mapped Office Suite behind architectural glass!
            float cellHash  = Hash21(float2(bayIdx + bldSeed, floorIdx * 1.7f));
            float cellHash2 = Hash21(float2(bayIdx * 3.1f + bldSeed, floorIdx * 5.7f));
            float blindDrop = 0.48f + 0.44f * frac(cellHash * 7.31f);
            float2 paneUV   = saturate(float2((fx - 0.085f) / 0.83f, (fy - 0.26f) / 0.66f));
            float nightF    = saturate(gSkyParams.w) * (1.0f - saturate(gSkyParams.x) * 0.85f);
            float rEmit = 0.0f;
            float3 rEmitCol = float3(1.0f, 0.86f, 0.60f);
            float3 roomCol  = TraceInteriorRoom(paneUV, V, N, cellHash, cellHash2, nightF, blindDrop, rEmit, rEmitCol);

            // Architectural smoke-glass exterior tint blended with deep 3D parallax interior
            albedo    = lerp(roomCol * 0.68f, float3(0.18f, 0.25f, 0.31f), 0.34f);
            metallic  = 0.10f;
            roughness = 0.09f;
            glassPaneStrength = 0.68f;
            extraEmissive     = rEmit;
            extraEmissiveCol  = rEmitCol;
        }
        alpha = 1.0f;
    }
    // =========================================================================
    // 4C. MASONRY, BRICK, LIMESTONE, CONCRETE & STUCCO OKC BUILDING WALLS
    // =========================================================================
    else if (isFacade && abs(input.worldNormal.y) <= 0.68f)
    {
        float along = (abs(input.worldNormal.x) > 0.5f) ? input.worldPos.z : input.worldPos.x;
        float2 fp   = float2(along, input.worldPos.y);
        float bldId = Hash21(float2(floor(input.worldPos.x * 0.045f), floor(input.worldPos.z * 0.045f)));

        // 6-era OKC architectural masonry tint (brick, limestone, buff concrete, terracotta, slate, warm stucco)
        float3 eraTint = float3(0.56f, 0.53f, 0.49f);
        if      (bldId < 0.18f) eraTint = float3(0.48f, 0.24f, 0.18f); // Historic OKC red brick
        else if (bldId < 0.36f) eraTint = float3(0.62f, 0.57f, 0.48f); // Warm Oklahoma limestone
        else if (bldId < 0.54f) eraTint = float3(0.50f, 0.49f, 0.47f); // Weathered gray concrete
        else if (bldId < 0.72f) eraTint = float3(0.58f, 0.43f, 0.33f); // Bricktown terracotta
        else if (bldId < 0.86f) eraTint = float3(0.36f, 0.37f, 0.39f); // Industrial charcoal slate
        else                    eraTint = float3(0.64f, 0.58f, 0.50f); // Warm stucco / sandstone

        float wallGrain = (ValueNoise2D(fp * 5.5f) - 0.5f) * 0.14f + (ValueNoise2D(fp * 1.1f) - 0.5f) * 0.10f;
        float courseSeam = smoothstep(0.92f, 0.98f, frac(input.worldPos.y * 0.95f));
        float3 wallCol = clamp(lerp(albedo, albedo * eraTint * 1.85f, 0.78f) * (1.0f + wallGrain) * (1.0f - courseSeam * 0.14f) + eraTint * 0.10f, 0.10f, 0.82f);

        // Ground-floor recessed parallax storefront display windows (0.55m..2.90m)
        float shopBayW = 4.2f;
        float sfx = frac(along / shopBayW);
        bool inShopGlass = (input.worldPos.y > 0.55f && input.worldPos.y < 2.90f) && (sfx > 0.10f && sfx < 0.90f);
        bool inShopFrame = (input.worldPos.y > 0.48f && input.worldPos.y < 2.98f) && (sfx > 0.07f && sfx < 0.93f) && !inShopGlass;

        // Recessed individual architectural windows (upper floors above 3.2m)
        float floorH = 3.8f;
        float bayW   = 3.0f;
        float fy = frac(input.worldPos.y / floorH);
        float fx = frac(along / bayW);
        bool inWin  = (input.worldPos.y > 3.2f) && (fx > 0.22f && fx < 0.78f) && (fy > 0.24f && fy < 0.78f);
        bool inSill = (input.worldPos.y > 3.2f) && (fx > 0.18f && fx < 0.82f) && (fy >= 0.18f && fy <= 0.24f);

        if (inShopGlass)
        {
            // Lightweight analytical parallax interior-mapping ray-box behind reflective shop glass
            float shopBayIdx = floor(along / shopBayW);
            float sHash = Hash21(float2(shopBayIdx + bldId * 19.0f, bldId * 7.3f));
            float2 uvp = float2((sfx - 0.10f) / 0.80f, (input.worldPos.y - 0.55f) / 2.35f);
            float3 wallTan = (abs(N.x) > 0.5f) ? float3(0, 0, 1) : float3(1, 0, 0);
            float3 viewLocal = float3(dot(-V, wallTan), -V.y, max(abs(dot(-V, N)), 0.18f));
            float roomDepth = 0.85f;
            float2 tWall = ((step(0.0f, viewLocal.xy) - uvp) / (viewLocal.xy + float2(1e-4f, 1e-4f)));
            float tBack = roomDepth / viewLocal.z;
            float tHit = min(min(tWall.x, tWall.y), tBack);
            float2 hitUV = saturate(uvp + viewLocal.xy * tHit);
            float3 warmWall = lerp(float3(0.42f, 0.34f, 0.26f), float3(0.32f, 0.36f, 0.40f), sHash);
            float3 roomCol = warmWall;
            if (tHit >= tBack - 0.01f)
            {
                // Back display wall with warm shelving bands
                float shelf = smoothstep(0.42f, 0.50f, frac(hitUV.y * 3.5f));
                roomCol = warmWall * (0.62f + 0.38f * shelf);
            }
            else if (tWall.y < tWall.x)
            {
                // Ceiling (warm recessed light) or wood/tile floor
                roomCol = (viewLocal.y > 0.0f)
                    ? float3(0.68f, 0.60f, 0.46f) * (0.75f + 0.25f * step(0.35f, hitUV.x) * step(hitUV.x, 0.65f))
                    : float3(0.24f, 0.19f, 0.15f);
            }
            else
            {
                roomCol = warmWall * 0.78f;
            }
            float mullion = step(abs(uvp.x - 0.50f), 0.018f) + step(abs(uvp.y - 0.72f), 0.022f);
            if (mullion > 0.5f)
            {
                albedo = float3(0.11f, 0.12f, 0.13f);
                metallic = 0.25f;
                roughness = 0.45f;
                glassPaneStrength = 0.0f;
            }
            else
            {
                albedo = roomCol * 0.55f;
                metallic = 0.05f;
                roughness = 0.10f;
                glassPaneStrength = 0.44f;
                float shopOpen = step(0.58f, sHash);
                float interiorGlow = 0.08f + shopOpen * 0.30f * saturate(gSkyParams.w) * (1.0f - saturate(gSkyParams.x) * 0.55f);
                extraEmissive = interiorGlow * (0.68f + 0.32f * sHash);
                extraEmissiveCol = lerp(float3(1.0f, 0.84f, 0.58f), float3(0.95f, 0.92f, 0.84f), sHash);
            }
        }
        else if (inShopFrame)
        {
            albedo = float3(0.12f, 0.13f, 0.14f);
            metallic = 0.30f;
            roughness = 0.42f;
            glassPaneStrength = 0.0f;
        }
        else

        if (inWin)
        {
            // v3.3.0: Recessed architectural window frame + mullion bars + varied subtle interior lighting
            bool winOuterFrame = (fx < 0.26f || fx > 0.74f || fy < 0.28f || fy > 0.74f);
            bool winBar = (abs(fx - 0.50f) < 0.022f) || (abs(fy - 0.52f) < 0.022f);
            if (winOuterFrame || winBar)
            {
                albedo    = winOuterFrame ? (wallCol * 0.45f + float3(0.06f, 0.06f, 0.07f)) : float3(0.14f, 0.14f, 0.15f);
                metallic  = winOuterFrame ? 0.22f : 0.18f;
                roughness = winOuterFrame ? 0.55f : 0.62f;
                glassPaneStrength = 0.0f;
            }
            else
            {
                // v3.5.0: True 3D Raycast Interior-Mapped Rooms behind OKC Brick & Limestone windows!
                float floorIdx = floor(input.worldPos.y / floorH);
                float bayIdx   = floor(along / bayW);
                float wHash    = Hash21(float2(bayIdx + bldId * 37.0f, floorIdx * 2.3f));
                float wHash2   = Hash21(float2(bayIdx * 5.3f + bldId * 13.0f, floorIdx * 7.1f));
                float2 wUV     = saturate(float2((fx - 0.26f) / 0.48f, (fy - 0.28f) / 0.46f));
                float nightF   = saturate(gSkyParams.w) * (1.0f - saturate(gSkyParams.x) * 0.85f);
                float blindDrop = 0.55f + 0.40f * wHash2;
                float rEmit = 0.0f;
                float3 rEmitCol = float3(0.96f, 0.78f, 0.52f);
                float3 roomCol  = TraceInteriorRoom(wUV, V, N, wHash, wHash2, nightF, blindDrop, rEmit, rEmitCol);

                albedo    = lerp(roomCol * 0.62f, float3(0.10f, 0.13f, 0.17f), 0.30f);
                metallic  = 0.06f;
                roughness = 0.11f;
                glassPaneStrength = 0.46f;
                extraEmissive     = rEmit * 0.82f;
                extraEmissiveCol  = rEmitCol;
            }
        }
        else if (inSill)
        {
            // Concrete / limestone window sill ledge
            albedo    = wallCol * 0.78f;
            metallic  = 0.0f;
            roughness = 0.90f;
            glassPaneStrength = 0.0f;
        }
        else
        {
            // Solid, matte, textured masonry / concrete wall with subtle ground-contact crevice AO!
            float groundAO = lerp(0.72f, 1.0f, smoothstep(0.0f, 1.85f, max(input.worldPos.y, 0.0f)));
            albedo    = wallCol * groundAO;
            metallic  = 0.0f;
            roughness = clamp(0.84f + (ValueNoise2D(fp * 2.3f) - 0.5f) * 0.14f, 0.78f, 0.95f);
            glassPaneStrength = 0.0f;
        }
    }
    // =========================================================================
    // 4D. ROAD ASPHALT & SIDEWALK / GRASS MICRO-DETAIL
    // =========================================================================
    else if (input.worldNormal.y > 0.70f && !isWaterSurf && !isDinoSkin && !isSatGround)
    {
        float2 wp = input.worldPos.xz;
        float nMacro = ValueNoise2D(wp * 0.35f);
        float nFine  = ValueNoise2D(wp * 4.2f);
        float nMicro = ValueNoise2D(wp * 22.0f);
        if (isRoadSurf)
        {
            float agg = (nMicro - 0.5f) * 0.24f + (nFine - 0.5f) * 0.14f + (nMacro - 0.5f) * 0.08f;
            albedo = max(albedo * (1.0f + agg * detailFade), 0.005f);
            roughness = clamp(lerp(roughness, 0.68f + nFine * 0.24f, detailFade * 0.7f), 0.48f, 0.96f);
            metallic = 0.0f;
        }
        else if (gTexFlags.z < 0.0f)
        {
            float blades = ValueNoise2D(wp * 16.0f);
            albedo = max(albedo * (0.88f + 0.24f * blades * detailFade), 0.01f);
            roughness = clamp(0.68f + (1.0f - blades) * 0.26f, 0.55f, 0.98f);
        }
    }

    // =========================================================================
    // 5. VEHICLE CRUMPLE SCRATCHED STEEL / CHARRED WRECK & WET-ROAD SHEEN
    // =========================================================================
    if (input.dentAmount > 0.02f)
    {
        float scratch = saturate(input.dentAmount * 1.4f);
        albedo    = lerp(albedo, float3(0.32f, 0.33f, 0.35f), scratch * 0.55f);
        metallic  = lerp(metallic, 0.65f, scratch * 0.50f);
        roughness = lerp(roughness, 0.46f, scratch * 0.65f);
    }
    if (gCarDamageFlags.y > 0.02f)
    {
        float charW = saturate(gCarDamageFlags.y);
        albedo    = lerp(albedo, float3(0.03f, 0.03f, 0.035f), charW * 0.85f);
        roughness = lerp(roughness, 0.94f, charW * 0.85f);
        metallic *= (1.0f - charW * 0.8f);
    }

    float wet = saturate(gWeatherParams.y);
    float wetPuddleFactor = 0.0f;
    if (wet > 0.05f && input.worldNormal.y > 0.78f && (isSatGround || isRoadSurf) && !isFacade && !isGlass)
    {
        // v3.4.0: Multi-scale rain puddles + animated raindrop ripple normals + mirror-slick wet asphalt PBR!
        float pMacro = ValueNoise2D(input.worldPos.xz * 0.11f);
        float pMed   = ValueNoise2D(input.worldPos.xz * 0.38f + float2(7.3f, 3.1f));
        float puddle = smoothstep(0.32f, 0.66f, pMacro * 0.68f + pMed * 0.32f);
        float wetLocal = saturate(wet * (0.72f + 0.28f * puddle));
        wetPuddleFactor = wetLocal * (0.45f + 0.55f * puddle);
        albedo *= (1.0f - wetLocal * 0.32f);
        roughness = lerp(roughness, lerp(0.16f, 0.055f, puddle), wetLocal * 0.88f);
        if (wet > 0.22f && camDist < 55.0f)
        {
            float tRip = gCameraPos.w * 4.2f;
            float2 rpUV = input.worldPos.xz * 2.6f;
            float r1 = sin(length(frac(rpUV) - 0.5f) * 26.0f - tRip);
            float r2 = sin(length(frac(rpUV * 1.37f + float2(0.41f, 0.67f)) - 0.5f) * 22.0f - tRip * 1.18f);
            float ripAmp = wetPuddleFactor * 0.032f * saturate(1.0f - camDist / 55.0f);
            N = normalize(N + float3(r1 * ripAmp, 0.0f, r2 * ripAmp));
        }
    }
    else if (wet > 0.15f && !isFacade && !isGlass && !isWaterSurf && !isDinoSkin && input.worldNormal.y > 0.15f)
    {
        // Glossy rainwater clearcoat sheen on cars and street props during rain
        roughness = lerp(roughness, max(roughness * 0.55f, 0.08f), wet * 0.55f);
    }

    // =========================================================================
    // 6. COOK-TORRANCE PBR DIRECT SUN + CSM SHADOWS + HEMISPHERE IBL
    // =========================================================================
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

    float shadow   = SampleCSM(input.shadowPosNear, input.shadowPosFar, camDist, NdotL);
    float3 radiance = gSunColor.rgb * gSunDir.w;
    float3 Lo       = (kD * albedo / PI + spec) * radiance * NdotL * shadow;

    // Backlit sunlight translucency on alpha-cutout tree leaf cards
    if (gExtraFlags.z > 0.01f)
    {
        float backLit = pow(saturate(dot(-V, L)), 2.8f) * (0.35f + 0.65f * shadow);
        Lo += albedo * radiance * float3(1.12f, 1.05f, 0.62f) * backLit * 0.42f;
    }
    // Subtle skin/fabric subsurface wrap lighting on rigged human characters
    else if (gPbrFactors.w > 0.5f && !isDinoSkin)
    {
        float wrapDiff = saturate((dot(N, L) + 0.32f) / 1.32f) - NdotL;
        Lo += albedo * radiance * max(wrapDiff, 0.0f) * shadow * 0.22f;
    }

    float3 R       = reflect(-V, N);
    float  dayF    = gSkyParams.x;
    float3 skySpec = SampleEnvIBL(R, roughness, dayF);
    // v3.4.0: 24 Dynamic point lights (red/blue police lightbars, headlights, brake lights, muzzle flashes & explosions!)
    // True GGX + Fresnel specular casts vivid elongated reflections on rain-slick asphalt, cars, and wet walls.
    for (int li = 0; li < 24; ++li)
    {
        float lRad = gDynLightPosRad[li].w;
        float lInt = gDynLightCol[li].w;
        if (lRad > 0.01f && lInt > 0.001f)
        {
            float3 toL = gDynLightPosRad[li].xyz - input.worldPos;
            float distSq = dot(toL, toL);
            if (distSq < lRad * lRad)
            {
                float distL = sqrt(max(distSq, 1e-4f));
                float3 Lp = toL / distL;
                float u = saturate(1.0f - distL / lRad);
                float atten = (u * u) / (1.0f + distSq * 0.055f);
                float NdotLp = max(dot(N, Lp), 0.0f);
                float3 Hp = normalize(V + Lp);
                float NdotHp = max(dot(N, Hp), 0.0f);
                float HdotVp = max(dot(Hp, V), 0.0f);
                float effRough = max(roughness, 0.06f);
                float Dp = DistributionGGX(NdotHp, effRough);
                float3 Fp = FresnelSchlick(HdotVp, max(F0, float3(0.04f, 0.04f, 0.04f)));
                float wetBoost = 1.0f + wetPuddleFactor * 1.85f;
                float3 specP = (Dp * 0.28f * wetBoost) * Fp;
                Lo += (kD * albedo / PI * (0.18f + 0.82f * NdotLp) + specP * (0.35f + 0.65f * NdotLp)) * gDynLightCol[li].rgb * (lInt * atten);
            }
        }
    }

    // v3.3.0: Warm streetlight pools & lower-facade bounce at night so streets & buildings look alive, never pitch-black!
    float nightStreet = saturate(gSkyParams.w) * (1.0f - dayF);
    if (nightStreet > 0.02f && input.worldPos.y < 14.0f)
    {
        float2 lampCell = frac(input.worldPos.xz / 28.0f) - 0.5f;
        float lampDist = length(lampCell) * 28.0f;
        float pool = exp(-lampDist * lampDist * 0.014f);
        float hFade = saturate(1.0f - input.worldPos.y / 14.0f);
        float upBounce = 0.45f + 0.55f * saturate(N.y * 0.5f + 0.5f);
        Lo += albedo * float3(1.0f, 0.76f, 0.46f) * (pool * hFade * upBounce * nightStreet * 0.42f);
    }

    // v3.3.0: Lifted day/night hemisphere ambient fill + urban night skyglow so shadows & night streets stay crisp & vibrant on TV!
    float3 skyUp      = lerp(float3(0.22f, 0.28f, 0.42f), float3(0.54f, 0.74f, 1.00f), dayF);
    float3 groundDown = lerp(float3(0.16f, 0.15f, 0.18f), float3(0.36f, 0.31f, 0.25f), dayF);
    float3 hemiIrradiance = lerp(groundDown, skyUp, N.y * 0.5f + 0.5f) * gSkyParams.z;
    // Cool sky tint boost in shadowed crevices so shaded brick/sidewalks look alive instead of flat gray
    float shadowCool = (1.0f - shadow) * dayF;
    hemiIrradiance *= lerp(float3(1.0f, 1.0f, 1.0f), float3(0.86f, 0.96f, 1.16f), shadowCool * 0.55f);

    // Subtle ground-contact crevice AO under curbs, planters, cars, and feet
    float contactAO = (isWaterSurf || isSoftPart) ? 1.0f : lerp(0.80f, 1.0f, smoothstep(0.0f, 0.72f, max(input.worldPos.y, 0.0f)));

    // v3.5.0: Split-Sum BRDF IBL + Clearcoat reflection layer on glossy cars, chrome, and wet roads
    float3 F_ibl        = FresnelSchlickRoughness(NdotV, F0, roughness);
    float3 kD_ibl       = (1.0f - F_ibl) * (1.0f - metallic);
    float3 envBrdf      = EnvBRDFApprox(F0, roughness, NdotV);
    float  wetSkyBoost  = 0.62f + wetPuddleFactor * 0.85f;
    float3 specIBL      = envBrdf * skySpec * wetSkyBoost;
    // Automotive clearcoat lobe for glossy vehicles & wet surfaces
    if (roughness < 0.34f && !isFacade && !isWaterSurf && !isDinoSkin)
    {
        float3 ccEnv = SampleEnvIBL(R, 0.06f, dayF);
        float  ccF   = 0.04f + 0.96f * pow(saturate(1.0f - NdotV), 5.0f);
        specIBL += ccEnv * ccF * (0.28f * (1.0f - roughness * 2.5f));
    }
    float3 ambient      = ((kD_ibl * albedo * hemiIrradiance * 0.95f) + specIBL) * contactAO;

    // Restrained Fresnel sky reflection ONLY on actual recessed glass window panes — NEVER on roofs or masonry!
    if (glassPaneStrength > 0.01f)
    {
        float fresnelGlass = pow(saturate(1.0f - NdotV), 3.2f);
        ambient += skySpec * (0.06f + 0.34f * fresnelGlass) * glassPaneStrength;
        alpha = 1.0f;
    }

    float emissive = gTexFlags.w;
    if (gExtraFlags.w > 0.5f)
        emissive *= gSkyParams.w;

    float3 color = ambient + Lo + albedo * emissive + extraEmissiveCol * extraEmissive;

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

    float sunsetW = saturate(gWeatherParams.x);
    if (sunsetW > 0.01f)
    {
        float3 colHorizon = float3(1.05f, 0.42f, 0.16f);
        float3 colMid     = float3(0.76f, 0.24f, 0.42f);
        float3 colZenith  = float3(0.11f, 0.12f, 0.32f);
        float3 okSunset   = lerp(colHorizon, colMid, smoothstep(0.00f, 0.26f, yUp));
        okSunset          = lerp(okSunset, colZenith, smoothstep(0.22f, 0.72f, yUp));
        float mieHalo = pow(sunDot, 5.0f) * pow(1.0f - yUp, 1.8f);
        okSunset += float3(1.35f, 0.68f, 0.24f) * mieHalo * 0.85f;
        sky = lerp(sky, okSunset, sunsetW * 0.82f);
    }

    float stormW = saturate(max(gWeatherParams.y, gWeatherParams.z * 0.75f));
    float3 stormSky = lerp(float3(0.28f, 0.32f, 0.38f), float3(0.12f, 0.14f, 0.20f), yUp);
    sky = lerp(sky, stormSky, stormW * 0.65f);
    sky += float3(0.75f, 0.82f, 1.0f) * saturate(gWeatherParams.w) * (0.45f + 0.55f * (1.0f - yUp));

    float sunDisc = pow(sunDot, 260.0f) * 4.2f + pow(sunDot, 14.0f) * (0.38f + 0.55f * sunsetW);
    sky += gSunColor.rgb * sunDisc * gSkyParams.x * (1.0f - stormW * 0.85f);

    float horiz = pow(1.0f - saturate(abs(dir.y)), 4.0f);
    sky = lerp(sky, gFogColor.rgb, horiz * 0.42f);
    return float4(max(sky, 0.0f), 1.0f);
}
