#pragma once
#include <d3d11.h>
#include <dxgi1_4.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <cstdint>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;
using namespace DirectX;

struct PbrVertex
{
    XMFLOAT3 pos;
    XMFLOAT3 normal;
    XMFLOAT2 uv;
    XMFLOAT4 tangent;
    uint32_t joints[4];
    float    weights[4];
};

struct alignas(16) FrameCB
{
    XMFLOAT4X4 view;
    XMFLOAT4X4 proj;
    XMFLOAT4X4 viewProj;
    XMFLOAT4X4 lightViewProjNear;
    XMFLOAT4X4 lightViewProjFar;
    XMFLOAT4   cameraPos;   // xyz = pos, w = time
    XMFLOAT4   sunDir;      // xyz = dir TO sun, w = sunIntensity
    XMFLOAT4   sunColor;    // rgb = color, w = fog density
    XMFLOAT4   fogColor;    // rgb = color, w = fog start
    XMFLOAT4   skyParams;     // x = dayFactor(0..1), y = cascadeSplitDist, z = ambientIntensity, w = nightLampBoost
    XMFLOAT4   weatherParams; // x = sunsetW(0..1), y = wetness(0..1), z = overcast(0..1), w = lightningFlash(0..1)
    static constexpr int MAX_DYN_LIGHTS = 24;
    XMFLOAT4   dynLightPosRad[MAX_DYN_LIGHTS]; // xyz = world pos, w = radius (sirens, headlights, brake lights, explosions, muzzle flashes)
    XMFLOAT4   dynLightCol[MAX_DYN_LIGHTS];    // rgb = linear HDR color, w = intensity
};

struct alignas(16) ObjectCB
{
    XMFLOAT4X4 world;
    XMFLOAT4X4 normalMatrix;
    XMFLOAT4   baseColorFactor;
    XMFLOAT4   pbrFactors;  // x = metallic, y = roughness, z = hasNormalMap, w = isSkinned
    XMFLOAT4   texFlags;    // x = hasBaseColorTex, y = hasRoughTex, z = uvScale, w = emissiveBoost
    XMFLOAT4   extraFlags;  // x = normalFlipY (1 = DirectX normal map), y = isGlass, z = alphaCutoff, w = nightEmissive
};

static constexpr int MAX_BONES = 96;

struct alignas(16) BoneCB
{
    XMFLOAT4X4 bones[MAX_BONES];
};

static constexpr int MAX_CAR_IMPACTS = 8;

struct alignas(16) CarDamageCB
{
    XMFLOAT4 impactPosRad[MAX_CAR_IMPACTS];   // xyz = local impact point, w = radius
    XMFLOAT4 impactDirDepth[MAX_CAR_IMPACTS]; // xyz = local inward dir, w = crush depth
    XMFLOAT4 damageFlags;                     // x = impactCount, y = charredWreck (0..1), z = halfW, w = halfL
};

struct alignas(16) PostCB
{
    XMFLOAT2 texelSize;
    float    bloomThreshold;
    float    bloomStrength;
    XMFLOAT2 blurDir;
    float    exposure;
    float    vignetteStrength;
    XMFLOAT4 playerDesat;   // x..w = P1..P4 grayscale desaturation (0..1) for GTA 'wasted' sequence
    XMFLOAT4 splitParams;   // x = activePlayers (1..4), y = rainVignette, z,w = pad
};

struct alignas(16) HudCB
{
    XMFLOAT2 screenSize;
    XMFLOAT2 pad;
};

struct PbrMaterial
{
    XMFLOAT4 baseColorFactor = { 1.0f, 1.0f, 1.0f, 1.0f };
    float metallicFactor = 0.0f;
    float roughnessFactor = 0.7f;
    float uvScale = 1.0f;
    float emissiveBoost = 0.0f;
    float alphaCutoff = 0.0f;
    bool  isTransparent = false;
    bool  isGlass = false;
    bool  normalFlipY = false;
    bool  nightEmissive = false;
    uint8_t bodyPart = 0; // 0=None, 1=Skin, 2=Hair, 3=Jacket, 4=Pants, 5=Shoes, 6=Eyes
    uint8_t surfaceType = 0; // 0=Standard, 1=Glass, 2=Water, 3=DinoSkin, 4=SatelliteGround, 5=BuildingFacade, 6=RoadAsphalt
    ComPtr<ID3D11ShaderResourceView> baseColorSRV;
    ComPtr<ID3D11ShaderResourceView> normalSRV;
    ComPtr<ID3D11ShaderResourceView> roughSRV;
};

struct HumanAppearance
{
    XMFLOAT4 skin   = { 0.86f, 0.67f, 0.53f, 1.0f };
    XMFLOAT4 hair   = { 0.18f, 0.12f, 0.08f, 1.0f };
    XMFLOAT4 jacket = { 0.78f, 0.20f, 0.20f, 1.0f };
    XMFLOAT4 pants  = { 0.22f, 0.32f, 0.48f, 1.0f };
    XMFLOAT4 shoes  = { 0.88f, 0.88f, 0.90f, 1.0f };
};

struct AABB
{
    XMFLOAT3 minPt;
    XMFLOAT3 maxPt;
};

// Texture loading helpers (implemented in gltf_model.cpp)
ComPtr<ID3D11ShaderResourceView> LoadTextureFromFile(ID3D11Device* device, ID3D11DeviceContext* ctx, const std::string& path);
ComPtr<ID3D11ShaderResourceView> LoadTextureFromMemory(ID3D11Device* device, ID3D11DeviceContext* ctx, const unsigned char* data, int sizeBytes);
ComPtr<ID3D11ShaderResourceView> CreateSolidTexture(ID3D11Device* device, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
