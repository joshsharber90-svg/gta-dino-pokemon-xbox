#pragma once
#include "d3d_types.h"
#include "gltf_model.h"
#include <memory>

struct StaticMeshDraw
{
    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    uint32_t indexCount = 0;
    XMMATRIX world = XMMatrixIdentity();
    PbrMaterial material;
};

struct RoamingEntity
{
    GltfModel* model = nullptr;
    XMFLOAT3 pos = { 0, 0, 0 };
    float yaw = 0.0f;
    float scale = 1.0f;
    float speed = 2.0f;
    float orbitRadius = 12.0f;
    XMFLOAT2 orbitCenter = { 0, 0 };
    float phase = 0.0f;
    int idleAnim = -1;
    int walkAnim = -1;
    int roarAnim = -1;
    float animTime = 0.0f;
    bool isCar = false;
    bool isParked = false;
};

class CityWorld
{
public:
    bool Init(ID3D11Device* device, ID3D11DeviceContext* ctx, const std::string& assetRoot);
    void Update(float dt, float totalTime, float moveX, float moveZ, bool sprinting, float camYaw);
    void Draw(
        ID3D11DeviceContext* ctx,
        ID3D11Buffer* objectCB,
        ID3D11Buffer* boneCB,
        ID3D11ShaderResourceView* fallbackWhite,
        bool shadowPass
    );

    XMFLOAT3 GetPlayerPos() const { return m_playerPos; }
    float GetPlayerYaw() const { return m_playerYaw; }
    XMFLOAT3 ClampCameraPos(const XMFLOAT3& target, const XMFLOAT3& desiredCam) const;
    ID3D11ShaderResourceView* GetSkySRV() const { return m_skySRV.Get(); }

private:
    void AddBox(
        ID3D11Device* device,
        const XMFLOAT3& center,
        const XMFLOAT3& size,
        const PbrMaterial& mat,
        bool addCollider
    );

    PbrMaterial m_asphaltMat;
    PbrMaterial m_concreteMat;
    PbrMaterial m_brickMat;
    PbrMaterial m_grassMat;
    PbrMaterial m_barkMat;
    PbrMaterial m_glassMat;
    PbrMaterial m_foliageMat;
    PbrMaterial m_roadPaintWhite;
    PbrMaterial m_roadPaintYellow;
    PbrMaterial m_lampGlowMat;
    PbrMaterial m_lampPoleMat;

    ComPtr<ID3D11ShaderResourceView> m_skySRV;

    std::vector<StaticMeshDraw> m_staticDraws;
    std::vector<AABB> m_colliders;

    // Sculpted GLB models
    GltfModel m_playerModel;
    GltfModel m_trexModel;
    GltfModel m_brachModel;
    GltfModel m_trikeModel;
    GltfModel m_raptorModel;
    GltfModel m_stegoModel;
    GltfModel m_carModel;

    // Player state
    XMFLOAT3 m_playerPos = { 0.0f, 0.0f, 18.0f };
    float m_playerYaw = 3.14159f; // facing north toward park & dinos
    float m_playerAnimTime = 0.0f;
    int m_playerAnim = -1;
    int m_playerIdle = -1;
    int m_playerWalk = -1;
    int m_playerRun = -1;

    std::vector<RoamingEntity> m_entities;
};
