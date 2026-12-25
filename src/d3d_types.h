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
    XMFLOAT4X4 lightViewProj;
    XMFLOAT4   cameraPos;   // xyz = pos, w = time
    XMFLOAT4   sunDir;      // xyz = dir TO sun, w = intensity
    XMFLOAT4   sunColor;    // rgb = color, w = fog density
    XMFLOAT4   fogColor;    // rgb = color, w = fog start
};

struct alignas(16) ObjectCB
{
    XMFLOAT4X4 world;
    XMFLOAT4X4 normalMatrix;
    XMFLOAT4   baseColorFactor;
    XMFLOAT4   pbrFactors;  // x = metallic, y = roughness, z = hasNormalMap, w = isSkinned
    XMFLOAT4   texFlags;    // x = hasBaseColorTex, y = hasRoughTex, z = uvScale, w = emissiveBoost
    XMFLOAT4   extraFlags;  // x = normalFlipY (1 = DirectX normal map convention), yzw = reserved
};

static constexpr int MAX_BONES = 96;

struct alignas(16) BoneCB
{
    XMFLOAT4X4 bones[MAX_BONES];
};

struct PbrMaterial
{
    XMFLOAT4 baseColorFactor = { 1.0f, 1.0f, 1.0f, 1.0f };
    float metallicFactor = 0.0f;
    float roughnessFactor = 0.7f;
    float uvScale = 1.0f;
    float emissiveBoost = 0.0f;
    ComPtr<ID3D11ShaderResourceView> baseColorSRV;
    ComPtr<ID3D11ShaderResourceView> normalSRV;
    ComPtr<ID3D11ShaderResourceView> roughSRV;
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
