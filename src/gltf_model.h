#pragma once
#include "d3d_types.h"
#include <unordered_map>

struct GltfPrimitive
{
    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    uint32_t indexCount = 0;
    int materialIndex = -1;
    bool hasSkin = false;
};

struct GltfMesh
{
    std::vector<GltfPrimitive> primitives;
};

struct GltfNode
{
    std::string name;
    int parent = -1;
    std::vector<int> children;
    int meshIndex = -1;
    int skinIndex = -1;

    XMFLOAT3 baseT = { 0, 0, 0 };
    XMFLOAT4 baseR = { 0, 0, 0, 1 };
    XMFLOAT3 baseS = { 1, 1, 1 };
    bool hasMatrix = false;
    XMFLOAT4X4 baseMatrix;

    XMFLOAT3 animT = { 0, 0, 0 };
    XMFLOAT4 animR = { 0, 0, 0, 1 };
    XMFLOAT3 animS = { 1, 1, 1 };
    XMFLOAT4X4 worldMatrix;
};

struct GltfSkin
{
    std::vector<int> joints;
    std::vector<XMFLOAT4X4> inverseBindMatrices;
};

enum class AnimPath { Translation, Rotation, Scale };

struct GltfAnimChannel
{
    int targetNode = -1;
    AnimPath path = AnimPath::Translation;
    std::vector<float> times;
    std::vector<float> values;
};

struct GltfAnimation
{
    std::string name;
    float duration = 0.0f;
    std::vector<GltfAnimChannel> channels;
};

class GltfModel
{
public:
    bool Load(ID3D11Device* device, ID3D11DeviceContext* ctx, const std::string& path);
    int FindAnimation(const std::string& substr) const;
    void UpdateAnimation(int animIndex, float timeSec);
    void Draw(
        ID3D11DeviceContext* ctx,
        ID3D11Buffer* objectCB,
        ID3D11Buffer* boneCB,
        const XMMATRIX& rootWorld,
        ID3D11ShaderResourceView* fallbackWhite,
        bool shadowPass,
        bool transparentPass = false,
        const XMFLOAT4& tintMul = { 1.0f, 1.0f, 1.0f, 1.0f }
    ) const;

    float GetMinY() const { return m_minY; }
    float GetHeight() const { return m_maxY - m_minY; }
    float GetRadius() const { return m_radius; }
    bool IsLoaded() const { return !m_meshes.empty(); }

private:
    void ComputeWorldMatrices();
    void ComputeBounds();

    std::vector<PbrMaterial> m_materials;
    std::vector<GltfMesh> m_meshes;
    std::vector<GltfNode> m_nodes;
    std::vector<int> m_rootNodes;
    std::vector<GltfSkin> m_skins;
    std::vector<GltfAnimation> m_animations;

    float m_minY = 0.0f;
    float m_maxY = 1.0f;
    float m_radius = 1.0f;
};
