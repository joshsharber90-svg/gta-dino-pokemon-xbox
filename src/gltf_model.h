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

// v2.1 draw-call batch: primitives sharing one material, merged into one VB/IB.
struct GltfBatch
{
    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    uint32_t indexCount = 0;
    int materialIndex = -1;
    bool transparent = false;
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
    bool isLocomotionClip = false;
    bool hasHipsYBounds = false;
    float hipsMinY = 0.0f;
    float hipsMeanY = 0.0f;
    float soleFloorLiftY = 0.0f;
    std::vector<GltfAnimChannel> channels;
};

struct UpperBodyPose
{
    bool active = false;
    XMFLOAT3 spineEuler    = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 chestEuler    = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 headEuler     = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 armREuler     = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 foreArmREuler = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 armLEuler     = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 foreArmLEuler = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 handREuler    = { 0.0f, 0.0f, 0.0f };
};

class GltfModel
{
public:
    bool Load(ID3D11Device* device, ID3D11DeviceContext* ctx, const std::string& path);
    bool LoadVehicle(ID3D11Device* device, ID3D11DeviceContext* ctx, const std::string& path);
    int FindAnimation(const std::string& substr) const;
    void UpdateAnimation(int animIndex, float timeSec);
    void ApplyUpperBodyPose(const UpperBodyPose& pose);
    void ApplyDinoAmbientPose(float timeSec, float seed, bool isHerbivore, bool isFlyer, bool isMoving, float speed);
    void ApplyFlyerGroundPose(bool moving, float flapPhase, float timeSec);
    void ApplyFlyerWingPose(float flapPhase, float flapAmp, float glideBlend, float bankRoll, float pitch, float timeSec);
    XMMATRIX GetJointWorldMatrix(const char* nameSubstr) const;
    XMMATRIX GetRightHandWorldMatrix(const XMMATRIX& modelRootWorld) const;
    XMMATRIX GetLeftHandWorldMatrix(const XMMATRIX& modelRootWorld) const;
    // Exact (case-insensitive, prefix-stripped) joint lookup in world space; returns false if absent.
    bool GetExactJointWorldMatrix(const char* exactName, const XMMATRIX& modelRootWorld, XMMATRIX& outWorld) const;
    // Curl the finger bones of one hand closed around a firearm grip (amount 0..1).
    void ApplyFingerGripCurl(bool rightHand, float amount);
    void Draw(
        ID3D11DeviceContext* ctx,
        ID3D11Buffer* objectCB,
        ID3D11Buffer* boneCB,
        const XMMATRIX& rootWorld,
        ID3D11ShaderResourceView* fallbackWhite,
        bool shadowPass,
        bool transparentPass = false,
        const XMFLOAT4& tintMul = { 1.0f, 1.0f, 1.0f, 1.0f },
        const HumanAppearance* appearance = nullptr,
        uint8_t surfaceTypeOverride = 0,
        bool allowAlphaMaskShadow = true
    ) const;
    void DrawVehicle(
        ID3D11DeviceContext* ctx,
        ID3D11Buffer* objectCB,
        ID3D11Buffer* boneCB,
        const XMMATRIX& rootWorld,
        ID3D11ShaderResourceView* fallbackWhite,
        bool shadowPass,
        bool transparentPass,
        const XMFLOAT4& tintMul,
        float wheelSpin,
        float steerAngle,
        float driverDoorAngle,
        float rearWheelSpin = -1e9f,
        float bodyRoll = 0.0f,
        float bodyPitch = 0.0f,
        float suspHeave = 0.0f
    ) const;

    float GetMinY() const { return m_minY; }
    void  SetAutoGround(bool enable) { m_autoGround = enable; }
    float GetHeight() const { return m_maxY - m_minY; }
    float GetRadius() const { return m_radius; }
    XMFLOAT3 GetDriverDoorPivot() const { return m_vehPivots[5]; }
    bool IsLoaded() const { return !m_meshes.empty(); }

    // Draw-call statistics (for diagnostics / review)
    uint32_t GetSourcePrimitiveCount() const { return m_sourcePrimCount; }
    uint32_t GetOpaqueBatchCount() const { return m_opaqueBatchCount; }
    uint32_t GetTransparentBatchCount() const { return m_transparentBatchCount; }
    bool HasShadowMesh() const { return m_shadowIndexCount > 0; }

private:
    void ComputeWorldMatrices();
    void ComputeBounds();
    void BuildBatches(ID3D11Device* device);
    void DrawLegacy(
        ID3D11DeviceContext* ctx,
        ID3D11Buffer* objectCB,
        ID3D11Buffer* boneCB,
        const XMMATRIX& rootWorld,
        ID3D11ShaderResourceView* fallbackWhite,
        bool shadowPass,
        bool transparentPass,
        const XMFLOAT4& tintMul,
        const HumanAppearance* appearance,
        uint8_t surfaceTypeOverride = 0) const;
    void UploadNodePalette(ID3D11DeviceContext* ctx, ID3D11Buffer* boneCB) const;
    void UploadVehiclePalette(ID3D11DeviceContext* ctx, ID3D11Buffer* boneCB, float wheelSpin, float steerAngle, float driverDoorAngle, float rearWheelSpin = -1e9f,
        float bodyRoll = 0.0f,
        float bodyPitch = 0.0f,
        float suspHeave = 0.0f) const;
    void DrawBatchesOnly(
        ID3D11DeviceContext* ctx,
        ID3D11Buffer* objectCB,
        const XMMATRIX& rootWorld,
        ID3D11ShaderResourceView* fallbackWhite,
        bool shadowPass,
        bool transparentPass,
        const XMFLOAT4& tintMul,
        uint8_t surfaceTypeOverride,
        bool allowAlphaMaskShadow = true) const;

    std::vector<PbrMaterial> m_materials;
    std::vector<std::string> m_materialNames; // glTF material names, parallel to m_materials
    std::vector<GltfMesh> m_meshes;
    std::vector<GltfNode> m_nodes;
    std::vector<int> m_rootNodes;
    std::vector<GltfSkin> m_skins;
    std::vector<GltfAnimation> m_animations;

    // CPU copies kept until batches are built (freed afterwards)
    struct CpuPrim
    {
        std::vector<PbrVertex> verts;
        std::vector<uint32_t> indices;
        int materialIndex = -1;
        bool hasSkin = false;
    };
    std::vector<std::vector<CpuPrim>> m_cpuMeshes;

    std::vector<GltfBatch> m_batches;          // merged per material group
    ComPtr<ID3D11Buffer> m_shadowVB;           // single combined opaque shadow mesh
    ComPtr<ID3D11Buffer> m_shadowIB;
    uint32_t m_shadowIndexCount = 0;
    bool m_batched = false;                    // batches valid (unskinned models)
    bool m_hasAlphaMask = false;               // any material uses alpha MASK (foliage leaf cards)
    bool m_batchesUseNodePalette = false;      // animated rigid nodes -> node matrices as bones
    bool m_anySkin = false;
    bool m_isVehicleRig = false;
    bool m_vehRigReady = false;
    XMFLOAT3 m_vehPivots[6] = {};

    uint32_t m_sourcePrimCount = 0;
    uint32_t m_opaqueBatchCount = 0;
    uint32_t m_transparentBatchCount = 0;

    float m_minY = 0.0f;
    bool  m_autoGround = true; // v4.3.0: auto-ground every model's lowest vertex to local y = 0.000!
    float m_maxY = 1.0f;
    float m_radius = 1.0f;
};
