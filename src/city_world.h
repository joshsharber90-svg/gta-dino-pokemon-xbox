#pragma once
#include "asset_resolver.h"
#include "d3d_types.h"
#include "gameplay.h"
#include "gltf_model.h"
#include <memory>
#include <unordered_map>
#include <vector>

enum class StaticMatBucket
{
    Asphalt = 0,
    Concrete,
    Brick,
    Grass,
    Bark,
    Glass,
    Foliage,
    PaintWhite,
    PaintYellow,
    LampGlow,
    LampPole,
    ArenaStone,
    GoldAccent,
    Water,
    RedAccent,
    SatelliteGround,
    StorefrontSign,
    RoadLabel,
    MetalWarehouse,
    Limestone,
    ResidentialSiding,
    DarkBronzeTower,
    BrickPaver,
    RedSoil,
    OkcSign,
    PoliceDecal,
    Count
};

struct BatchedStaticMesh
{
    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    uint32_t indexCount = 0;
    PbrMaterial material;
};

struct TrafficCar
{
    XMFLOAT3 pos = { 0, 0, 0 };
    float yaw = 0.0f;
    float currentSpeed = 0.0f;
    float maxSpeed = 8.5f;
    std::vector<XMFLOAT2> waypoints;
    size_t nextWp = 0;
    XMFLOAT4 tint = { 1, 1, 1, 1 };
};

enum class WorldPropKind
{
    TreeOak = 0,
    TreePine,
    Bush,
    StreetLamp,
    Bench,
    Hydrant,
    Trashcan,
    Hvac,
    PlanterBox,
    PottedPlant,
    CafeSet,
    Count
};

struct WorldPropInstance
{
    XMFLOAT3 pos = { 0, 0, 0 };
    float yaw = 0.0f;
    float scale = 1.0f;
    WorldPropKind kind = WorldPropKind::TreeOak;
};

struct SidewalkPedestrian
{
    XMFLOAT3 pos = { 0, 0, 0 };
    float yaw = 0.0f;
    float speed = 1.9f;
    float animTime = 0.0f;
    std::vector<XMFLOAT2> waypoints;
    size_t nextWp = 0;
    XMFLOAT4 tint = { 1, 1, 1, 1 };
};

class CityWorld
{
public:
    bool Init(ID3D11Device* device, ID3D11DeviceContext* ctx, const AssetResolver& resolver, GameplayState& gp);
    void RebuildStaticCityGeometry(ID3D11Device* device, const AssetResolver& resolver, GameplayState& gp);
    void UpdateAI(float dt, float totalTime, const GameplayState& gp, int activePlayers);
    struct CullContext
    {
        XMFLOAT3 camPos = { 0, 0, 0 };
        XMFLOAT2 camFwdXZ = { 0, 1 };
        float    cosHalfFov = -1.0f; // <= -0.99 disables cone test (shadow cascades)
        float    nearBubble = 12.0f;
        int      activePlayers = 1;
        int      viewportPlayerIdx = 0;
        bool     isShadowPass = false;
        bool     isFarShadow = false;
        bool     allowAlphaMaskShadows = true;
    };

    void Draw(
        ID3D11DeviceContext* ctx,
        ID3D11Buffer* objectCB,
        ID3D11Buffer* boneCB,
        ID3D11Buffer* carDamageCB,
        ID3D11ShaderResourceView* fallbackWhite,
        const GameplayState& gp,
        int activePlayers,
        bool shadowPass,
        bool transparentPass,
        const CullContext* cull = nullptr
    );

    // Drop cached GPU models so Init can reload them on a fresh device.
    void ReleaseGpuResourcesForReload() { m_dinoModels.clear(); }

    // v2.1 device-lost recovery: release every GPU object (batches, unit box, sky,
    // material textures, player/car/dino models) so nothing references the old device.
    void ResetGpuResources();

    const std::vector<AABB>& GetColliders() const { return m_colliders; }
    const std::vector<AABB>& GetCameraOccluders() const { return m_cameraOccluders; }
    const std::vector<BuildingDoor>& GetBuildingDoors() const { return m_buildingDoors; }
    ID3D11ShaderResourceView* GetSkySRV() const { return m_skySRV.Get(); }
    const std::vector<TrafficCar>& GetTrafficCars() const { return m_cars; }

private:
    struct BucketBuild
    {
        std::vector<PbrVertex> verts;
        std::vector<uint32_t> indices;
    };

    void AddStorefrontSign(
        BucketBuild buckets[],
        const XMFLOAT3& center,
        float width,
        float height,
        int faceDir,
        int atlasIdx
    );

    void AddBatchedBox(
        BucketBuild buckets[],
        StaticMatBucket bucket,
        const XMFLOAT3& center,
        const XMFLOAT3& size,
        bool addCollider
    );

    void AddPitchedRoof(
        BucketBuild buckets[],
        StaticMatBucket bucket,
        const XMFLOAT3& baseCenter,
        float width,
        float ridgeHeight,
        float depth,
        bool ridgeAlongX
    );

    void DrawUnitBox(
        ID3D11DeviceContext* ctx,
        ID3D11Buffer* objectCB,
        ID3D11ShaderResourceView* fallbackWhite,
        const XMMATRIX& world,
        const PbrMaterial& mat,
        bool shadowPass
    ) const;

    GltfModel* GetSpeciesModel(const GameplayState& gp, int speciesIdx);
    void DrawHeldWeapon(ID3D11DeviceContext* ctx, ID3D11Buffer* objectCB, ID3D11Buffer* boneCB, ID3D11ShaderResourceView* fallbackWhite, const XMMATRIX& handWorld, ToolSlot tool, bool shadowPass) const;
    void DrawTexturedQuad(ID3D11DeviceContext* ctx, ID3D11Buffer* objectCB, ID3D11ShaderResourceView* texSRV, ID3D11ShaderResourceView* fallbackWhite, const XMMATRIX& world, const XMFLOAT4& color, float emissiveBoost = 0.0f) const;
    void DrawDetailedVehicle(ID3D11DeviceContext* ctx, ID3D11Buffer* objectCB, ID3D11Buffer* boneCB, ID3D11Buffer* carDamageCB, ID3D11ShaderResourceView* fallbackWhite, const XMFLOAT3& pos, float yaw, float wheelSpin, const XMFLOAT4& bodyColor, bool isPolice, float sirenPhase, bool shadowPass, bool transparentPass = false, VehicleKind kind = VehicleKind::Sedan, float speed = 0.0f, float steer = 0.0f, const WorldVehicle* veh = nullptr, float doorAngleOverride = 0.0f) const;

    BatchedStaticMesh m_batches[static_cast<int>(StaticMatBucket::Count)];
    PbrMaterial m_materials[static_cast<int>(StaticMatBucket::Count)];

    // Reusable unit box for dynamic props (house stages, eggs, trees, minerals, arena accents)
    ComPtr<ID3D11Buffer> m_unitBoxVB;
    ComPtr<ID3D11Buffer> m_unitBoxIB;
    uint32_t m_unitBoxIdxCount = 0;
    ComPtr<ID3D11Buffer> m_quadVB;
    ComPtr<ID3D11Buffer> m_quadIB;

    ComPtr<ID3D11ShaderResourceView> m_skySRV;
    ComPtr<ID3D11ShaderResourceView> m_smokeSRV;
    ComPtr<ID3D11ShaderResourceView> m_contactShadowSRV;
    ComPtr<ID3D11ShaderResourceView> m_policeDecalSRV; // v3.5.0: OKC Police markings & Oklahoma license plates
    ComPtr<ID3D11Buffer> m_plateQuadVB;
    ComPtr<ID3D11Buffer> m_policeSideQuadVB;
    std::vector<AABB> m_colliders;
    std::vector<AABB> m_cameraOccluders;
    std::vector<BuildingDoor> m_buildingDoors;

    // Models
    GltfModel m_playerModel;
    // v4.2.0: Microsoft Rocketbox (MIT) rigged citizens. 0 male casual, 1 female casual,
    // 2 female business, 3 construction, 4 delivery, 5 OKCPD officer.
    GltfModel m_citizenModels[6];
    int m_citizenIdle[6] = { -1, -1, -1, -1, -1, -1 };
    int m_citizenWalk[6] = { -1, -1, -1, -1, -1, -1 };
    int m_citizenRun[6]  = { -1, -1, -1, -1, -1, -1 };
    GltfModel m_eggModel;
    GltfModel m_saddleModel;
    // v4.2.0 Pokemon-Style arena: fitted dino battle armor, keyed by model name + tier (e.g. "trex_t2")
    std::unordered_map<std::string, std::unique_ptr<GltfModel>> m_dinoArmorModels;
    void DrawPokemonArenaBattle(ID3D11DeviceContext* ctx, ID3D11Buffer* objectCB, ID3D11Buffer* boneCB, ID3D11ShaderResourceView* fallbackWhite, const GameplayState& gp, bool shadowPass, bool transparentPass);
    // v3.2.0: real artist-made CC BY 4.0 PBR firearm models (vinish.dev) — 0=Pistol, 1=Shotgun, 2=AssaultRifle, 3=SniperRifle, 4=RocketLauncher
    GltfModel m_gunModels[5];
    GltfModel m_carModels[12]; // 0=Sedan, 1=Pickup, 2=SUV, 3=SportsCoupe, 4=MuscleCar, 5=Police, 6=Hatchback, 7=Wagon, 8=Van, 9=Minivan, 10=StreetCoupe, 11=OffRoad4x4
    GltfModel m_worldPropModels[static_cast<int>(WorldPropKind::Count)]; // v3.0: Poly Haven CC0 3D trees & urban street props
    std::vector<WorldPropInstance> m_worldProps;
    std::unordered_map<std::string, std::unique_ptr<GltfModel>> m_dinoModels;

    int m_playerIdle = -1;
    int m_playerWalk = -1;
    int m_playerRun = -1;
    int m_playerRide = -1;

    struct TrafficSignalIntersection
    {
        XMFLOAT2 pos = { 0, 0 };
        float    cycleOffset = 0.0f;
    };
    std::vector<TrafficSignalIntersection> m_trafficSignals;
    std::vector<TrafficCar> m_cars;
    std::vector<SidewalkPedestrian> m_peds;
};
