#include "city_world.h"
#include <algorithm>
#include <cmath>

static void CreateBoxGeometry(
    ID3D11Device* device,
    float sx, float sy, float sz,
    float uvScaleX, float uvScaleY,
    ComPtr<ID3D11Buffer>& outVB,
    ComPtr<ID3D11Buffer>& outIB,
    uint32_t& outIndexCount)
{
    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    auto makeV = [](XMFLOAT3 p, XMFLOAT3 n, XMFLOAT2 uv, XMFLOAT4 t) {
        PbrVertex v = {};
        v.pos = p; v.normal = n; v.uv = uv; v.tangent = t;
        return v;
    };

    float uTop = sx / 4.0f * uvScaleX;
    float vTop = sz / 4.0f * uvScaleY;
    float uSideX = sx / 4.0f * uvScaleX;
    float uSideZ = sz / 4.0f * uvScaleX;
    float vSideY = sy / 4.0f * uvScaleY;

    std::vector<PbrVertex> verts = {
        // +Y (top)
        makeV({-hx,  hy, -hz}, {0, 1, 0}, {0, 0},       {1, 0, 0, 1}),
        makeV({ hx,  hy, -hz}, {0, 1, 0}, {uTop, 0},    {1, 0, 0, 1}),
        makeV({ hx,  hy,  hz}, {0, 1, 0}, {uTop, vTop}, {1, 0, 0, 1}),
        makeV({-hx,  hy,  hz}, {0, 1, 0}, {0, vTop},    {1, 0, 0, 1}),
        // -Y (bottom)
        makeV({-hx, -hy,  hz}, {0,-1, 0}, {0, 0},       {1, 0, 0, 1}),
        makeV({ hx, -hy,  hz}, {0,-1, 0}, {uTop, 0},    {1, 0, 0, 1}),
        makeV({ hx, -hy, -hz}, {0,-1, 0}, {uTop, vTop}, {1, 0, 0, 1}),
        makeV({-hx, -hy, -hz}, {0,-1, 0}, {0, vTop},    {1, 0, 0, 1}),
        // +Z (front)
        makeV({-hx, -hy,  hz}, {0, 0, 1}, {0, vSideY},      {1, 0, 0, 1}),
        makeV({ hx, -hy,  hz}, {0, 0, 1}, {uSideX, vSideY}, {1, 0, 0, 1}),
        makeV({ hx,  hy,  hz}, {0, 0, 1}, {uSideX, 0},      {1, 0, 0, 1}),
        makeV({-hx,  hy,  hz}, {0, 0, 1}, {0, 0},           {1, 0, 0, 1}),
        // -Z (back)
        makeV({ hx, -hy, -hz}, {0, 0,-1}, {0, vSideY},      {-1, 0, 0, 1}),
        makeV({-hx, -hy, -hz}, {0, 0,-1}, {uSideX, vSideY}, {-1, 0, 0, 1}),
        makeV({-hx,  hy, -hz}, {0, 0,-1}, {uSideX, 0},      {-1, 0, 0, 1}),
        makeV({ hx,  hy, -hz}, {0, 0,-1}, {0, 0},           {-1, 0, 0, 1}),
        // +X (right)
        makeV({ hx, -hy,  hz}, {1, 0, 0}, {0, vSideY},      {0, 0,-1, 1}),
        makeV({ hx, -hy, -hz}, {1, 0, 0}, {uSideZ, vSideY}, {0, 0,-1, 1}),
        makeV({ hx,  hy, -hz}, {1, 0, 0}, {uSideZ, 0},      {0, 0,-1, 1}),
        makeV({ hx,  hy,  hz}, {1, 0, 0}, {0, 0},           {0, 0,-1, 1}),
        // -X (left)
        makeV({-hx, -hy, -hz}, {-1,0, 0}, {0, vSideY},      {0, 0, 1, 1}),
        makeV({-hx, -hy,  hz}, {-1,0, 0}, {uSideZ, vSideY}, {0, 0, 1, 1}),
        makeV({-hx,  hy,  hz}, {-1,0, 0}, {uSideZ, 0},      {0, 0, 1, 1}),
        makeV({-hx,  hy, -hz}, {-1,0, 0}, {0, 0},           {0, 0, 1, 1}),
    };

    std::vector<uint32_t> indices;
    for (uint32_t f = 0; f < 6; ++f)
    {
        uint32_t b = f * 4;
        indices.insert(indices.end(), { b, b + 1, b + 2, b, b + 2, b + 3 });
    }
    outIndexCount = static_cast<uint32_t>(indices.size());

    D3D11_BUFFER_DESC vbd = {};
    vbd.ByteWidth = static_cast<UINT>(verts.size() * sizeof(PbrVertex));
    vbd.Usage = D3D11_USAGE_IMMUTABLE;
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit = { verts.data(), 0, 0 };
    device->CreateBuffer(&vbd, &vinit, &outVB);

    D3D11_BUFFER_DESC ibd = {};
    ibd.ByteWidth = static_cast<UINT>(indices.size() * sizeof(uint32_t));
    ibd.Usage = D3D11_USAGE_IMMUTABLE;
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit = { indices.data(), 0, 0 };
    device->CreateBuffer(&ibd, &iinit, &outIB);
}

void CityWorld::AddBox(
    ID3D11Device* device,
    const XMFLOAT3& center,
    const XMFLOAT3& size,
    const PbrMaterial& mat,
    bool addCollider)
{
    StaticMeshDraw d;
    CreateBoxGeometry(device, size.x, size.y, size.z, 1.0f, 1.0f, d.vb, d.ib, d.indexCount);
    d.world = XMMatrixTranslation(center.x, center.y, center.z);
    d.material = mat;
    m_staticDraws.push_back(std::move(d));

    if (addCollider)
    {
        m_colliders.push_back({
            { center.x - size.x * 0.5f, center.y - size.y * 0.5f, center.z - size.z * 0.5f },
            { center.x + size.x * 0.5f, center.y + size.y * 0.5f, center.z + size.z * 0.5f }
        });
    }
}

bool CityWorld::Init(ID3D11Device* device, ID3D11DeviceContext* ctx, const std::string& assetRoot)
{
    std::string tex = assetRoot + "/textures/";
    std::string mod = assetRoot + "/models/";

    // Load Poly Haven 2K PBR texture sets
    m_asphaltMat.baseColorSRV = LoadTextureFromFile(device, ctx, tex + "asphalt_diff.jpg");
    m_asphaltMat.normalSRV    = LoadTextureFromFile(device, ctx, tex + "asphalt_nor.jpg");
    m_asphaltMat.roughSRV     = LoadTextureFromFile(device, ctx, tex + "asphalt_rough.jpg");
    m_asphaltMat.roughnessFactor = 0.85f;

    m_concreteMat.baseColorSRV = LoadTextureFromFile(device, ctx, tex + "concrete_diff.jpg");
    m_concreteMat.normalSRV    = LoadTextureFromFile(device, ctx, tex + "concrete_nor.jpg");
    m_concreteMat.roughSRV     = LoadTextureFromFile(device, ctx, tex + "concrete_rough.jpg");
    m_concreteMat.roughnessFactor = 0.78f;

    m_brickMat.baseColorSRV = LoadTextureFromFile(device, ctx, tex + "brick_diff.jpg");
    m_brickMat.normalSRV    = LoadTextureFromFile(device, ctx, tex + "brick_nor.jpg");
    m_brickMat.roughSRV     = LoadTextureFromFile(device, ctx, tex + "brick_rough.jpg");
    m_brickMat.roughnessFactor = 0.82f;

    m_grassMat.baseColorSRV = LoadTextureFromFile(device, ctx, tex + "grass_diff.jpg");
    m_grassMat.normalSRV    = LoadTextureFromFile(device, ctx, tex + "grass_nor.jpg");
    m_grassMat.roughSRV     = LoadTextureFromFile(device, ctx, tex + "grass_rough.jpg");
    m_grassMat.roughnessFactor = 0.90f;

    m_barkMat.baseColorSRV = LoadTextureFromFile(device, ctx, tex + "bark_diff.jpg");
    m_barkMat.normalSRV    = LoadTextureFromFile(device, ctx, tex + "bark_nor.jpg");
    m_barkMat.roughSRV     = LoadTextureFromFile(device, ctx, tex + "bark_rough.jpg");
    m_barkMat.roughnessFactor = 0.92f;

    m_skySRV = LoadTextureFromFile(device, ctx, tex + "sky_equirect.jpg");

    m_glassMat.baseColorFactor = { 0.08f, 0.14f, 0.22f, 1.0f };
    m_glassMat.metallicFactor = 0.35f;
    m_glassMat.roughnessFactor = 0.08f;

    m_foliageMat.baseColorFactor = { 0.16f, 0.34f, 0.14f, 1.0f };
    m_foliageMat.roughnessFactor = 0.85f;

    m_roadPaintWhite.baseColorFactor = { 0.88f, 0.88f, 0.86f, 1.0f };
    m_roadPaintWhite.roughnessFactor = 0.65f;

    m_roadPaintYellow.baseColorFactor = { 0.92f, 0.72f, 0.12f, 1.0f };
    m_roadPaintYellow.roughnessFactor = 0.65f;

    m_lampPoleMat.baseColorFactor = { 0.15f, 0.17f, 0.20f, 1.0f };
    m_lampPoleMat.metallicFactor = 0.85f;
    m_lampPoleMat.roughnessFactor = 0.35f;

    m_lampGlowMat.baseColorFactor = { 1.0f, 0.92f, 0.75f, 1.0f };
    m_lampGlowMat.emissiveBoost = 1.6f;

    // 1. Base Asphalt City Road Grid (160m x 160m)
    AddBox(device, { 0, -0.25f, 0 }, { 160.0f, 0.5f, 160.0f }, m_asphaltMat, false);

    // 2. Central Dinosaur Park Plaza (Grass + Concrete Curb)
    AddBox(device, { 0, 0.08f, -8.0f }, { 34.0f, 0.16f, 34.0f }, m_concreteMat, false);
    AddBox(device, { 0, 0.12f, -8.0f }, { 30.0f, 0.16f, 30.0f }, m_grassMat, false);

    // 3. Road Markings: double-yellow centerlines & white crosswalks
    for (float z = -70.0f; z <= 70.0f; z += 1.0f)
    {
        if (std::fabs(z + 8.0f) < 22.0f) continue;
        if (static_cast<int>(z) % 8 == 0)
        {
            AddBox(device, { -0.18f, 0.015f, z }, { 0.14f, 0.02f, 4.0f }, m_roadPaintYellow, false);
            AddBox(device, {  0.18f, 0.015f, z }, { 0.14f, 0.02f, 4.0f }, m_roadPaintYellow, false);
        }
    }
    // Crosswalk stripes in front of the park
    for (float x = -6.0f; x <= 6.0f; x += 1.4f)
    {
        AddBox(device, { x, 0.015f, 11.5f }, { 0.65f, 0.02f, 3.2f }, m_roadPaintWhite, false);
    }

    // 4. Multi-story PBR City Blocks (Sidewalks + Brick/Concrete Towers + Reflective Glass Windows)
    struct BuildingSpec { float x, z, w, d, h; bool brick; };
    std::vector<BuildingSpec> buildings = {
        { -34.0f, -34.0f, 18.0f, 18.0f, 22.0f, true  },
        { -34.0f,  -8.0f, 18.0f, 20.0f, 16.0f, false },
        { -34.0f,  22.0f, 18.0f, 18.0f, 26.0f, true  },
        {  34.0f, -34.0f, 18.0f, 18.0f, 28.0f, false },
        {  34.0f,  -8.0f, 18.0f, 20.0f, 18.0f, true  },
        {  34.0f,  22.0f, 18.0f, 18.0f, 20.0f, false },
        {  -8.0f, -44.0f, 22.0f, 16.0f, 30.0f, false },
        {  16.0f, -44.0f, 18.0f, 16.0f, 24.0f, true  },
        { -12.0f,  42.0f, 20.0f, 16.0f, 19.0f, true  },
        {  14.0f,  42.0f, 20.0f, 16.0f, 25.0f, false },
    };

    for (const auto& b : buildings)
    {
        // Raised concrete sidewalk pad around each building
        AddBox(device, { b.x, 0.10f, b.z }, { b.w + 5.0f, 0.20f, b.d + 5.0f }, m_concreteMat, false);
        // Main building tower
        AddBox(device, { b.x, b.h * 0.5f + 0.20f, b.z }, { b.w, b.h, b.d }, b.brick ? m_brickMat : m_concreteMat, true);
        // Roof parapet trim
        AddBox(device, { b.x, b.h + 0.55f, b.z }, { b.w + 0.6f, 0.7f, b.d + 0.6f }, m_concreteMat, false);
        // Reflective glass window bands every floor
        for (float y = 3.5f; y < b.h - 1.5f; y += 3.6f)
        {
            AddBox(device, { b.x, y, b.z }, { b.w + 0.14f, 1.7f, b.d - 2.4f }, m_glassMat, false);
            AddBox(device, { b.x, y, b.z }, { b.w - 2.4f, 1.7f, b.d + 0.14f }, m_glassMat, false);
        }
    }

    // 5. Park Trees (Bark trunks + multi-tier foliage) & Streetlamps
    XMFLOAT2 treeCoords[] = {
        {-12, -20}, {12, -20}, {-12, 4}, {12, 4}, {-13, -8}, {13, -8}
    };
    for (auto tc : treeCoords)
    {
        AddBox(device, { tc.x, 2.2f, tc.y }, { 0.7f, 4.4f, 0.7f }, m_barkMat, true);
        AddBox(device, { tc.x, 5.2f, tc.y }, { 3.6f, 2.4f, 3.6f }, m_foliageMat, false);
        AddBox(device, { tc.x, 6.8f, tc.y }, { 2.4f, 1.8f, 2.4f }, m_foliageMat, false);
    }

    XMFLOAT2 lampCoords[] = {
        {-18, 10}, {18, 10}, {-18, -26}, {18, -26}, {-18, 28}, {18, 28}
    };
    for (auto lc : lampCoords)
    {
        AddBox(device, { lc.x, 3.0f, lc.y }, { 0.22f, 6.0f, 0.22f }, m_lampPoleMat, false);
        AddBox(device, { lc.x, 6.1f, lc.y }, { 0.65f, 0.35f, 0.65f }, m_lampGlowMat, false);
    }

    // 6. Load Sculpted GLB Models
    m_playerModel.Load(device, ctx, mod + "soldier.glb");
    m_playerIdle = m_playerModel.FindAnimation("idle");
    m_playerWalk = m_playerModel.FindAnimation("walk");
    m_playerRun  = m_playerModel.FindAnimation("run");
    m_playerAnim = m_playerIdle;

    m_brachModel.Load(device, ctx, mod + "brachiosaurus.glb");
    m_trexModel.Load(device, ctx, mod + "trex.glb");
    m_trikeModel.Load(device, ctx, mod + "triceratops.glb");
    m_raptorModel.Load(device, ctx, mod + "velociraptor.glb");
    m_stegoModel.Load(device, ctx, mod + "stegosaurus.glb");
    m_carModel.Load(device, ctx, mod + "car_concept.glb");

    // 7. Spawn Roaming Dinosaurs, Cars & Rangers
    // Brachiosaurus in central Dinosaur Park Plaza
    if (m_brachModel.IsLoaded())
    {
        RoamingEntity e;
        e.model = &m_brachModel;
        e.orbitCenter = { -2.0f, -9.0f };
        e.orbitRadius = 6.5f;
        e.speed = 0.22f;
        e.scale = 1.0f;
        e.idleAnim = m_brachModel.FindAnimation("idle");
        e.walkAnim = m_brachModel.FindAnimation("walk");
        e.roarAnim = m_brachModel.FindAnimation("roar");
        m_entities.push_back(e);
    }
    // T-Rex patrolling main avenue north of the player
    if (m_trexModel.IsLoaded())
    {
        RoamingEntity e;
        e.model = &m_trexModel;
        e.orbitCenter = { 8.0f, 4.0f };
        e.orbitRadius = 11.0f;
        e.speed = 0.34f;
        e.scale = 1.0f;
        e.phase = 1.2f;
        e.idleAnim = m_trexModel.FindAnimation("idle");
        e.walkAnim = m_trexModel.FindAnimation("walk");
        e.roarAnim = m_trexModel.FindAnimation("roar");
        m_entities.push_back(e);
    }
    // Triceratops, Velociraptor, Stegosaurus
    if (m_trikeModel.IsLoaded())
    {
        RoamingEntity e;
        e.model = &m_trikeModel;
        e.orbitCenter = { -10.0f, -15.0f };
        e.orbitRadius = 5.5f;
        e.speed = 0.28f;
        e.phase = 2.4f;
        e.walkAnim = m_trikeModel.FindAnimation("walk");
        m_entities.push_back(e);
    }
    if (m_raptorModel.IsLoaded())
    {
        RoamingEntity e;
        e.model = &m_raptorModel;
        e.orbitCenter = { 10.0f, -14.0f };
        e.orbitRadius = 7.0f;
        e.speed = 0.65f;
        e.phase = 0.7f;
        e.walkAnim = m_raptorModel.FindAnimation("run");
        m_entities.push_back(e);
    }
    if (m_stegoModel.IsLoaded())
    {
        RoamingEntity e;
        e.model = &m_stegoModel;
        e.orbitCenter = { 0.0f, -26.0f };
        e.orbitRadius = 6.0f;
        e.speed = 0.25f;
        e.phase = 3.8f;
        e.walkAnim = m_stegoModel.FindAnimation("walk");
        m_entities.push_back(e);
    }
    // Driving & Parked Realistic Cars (car_concept.glb)
    if (m_carModel.IsLoaded())
    {
        // Driving car looping around the central park boulevard
        RoamingEntity c1;
        c1.model = &m_carModel;
        c1.orbitCenter = { 0.0f, -8.0f };
        c1.orbitRadius = 21.5f;
        c1.speed = 0.42f;
        c1.scale = 1.0f;
        c1.isCar = true;
        m_entities.push_back(c1);

        // Parked realistic cars curbside
        XMFLOAT3 parked[] = { { -14.5f, 0.0f, 20.0f }, { 14.5f, 0.0f, 24.0f }, { 19.5f, 0.0f, -12.0f } };
        float parkedYaw[] = { 0.0f, 3.14159f, 1.5708f };
        for (int i = 0; i < 3; ++i)
        {
            RoamingEntity cp;
            cp.model = &m_carModel;
            cp.pos = parked[i];
            cp.yaw = parkedYaw[i];
            cp.isCar = true;
            cp.isParked = true;
            m_entities.push_back(cp);
        }
    }

    return true;
}

void CityWorld::Update(float dt, float totalTime, float moveX, float moveZ, bool sprinting, float camYaw)
{
    // Un-inverted Left Stick movement relative to camera yaw
    float mag = std::sqrt(moveX * moveX + moveZ * moveZ);
    if (mag > 0.05f)
    {
        float speed = sprinting ? 9.5f : 4.8f;
        float sinY = std::sin(camYaw);
        float cosY = std::cos(camYaw);
        // Forward along camera view direction (sinY, cosY), right is (cosY, -sinY)
        float dx = (sinY * moveZ + cosY * moveX) * speed * dt;
        float dz = (cosY * moveZ - sinY * moveX) * speed * dt;

        XMFLOAT3 nextPos = { m_playerPos.x + dx, 0.0f, m_playerPos.z + dz };
        nextPos.x = std::clamp(nextPos.x, -68.0f, 68.0f);
        nextPos.z = std::clamp(nextPos.z, -68.0f, 68.0f);

        // Resolve AABB collisions against buildings
        const float r = 0.65f;
        for (const auto& box : m_colliders)
        {
            if (nextPos.x + r > box.minPt.x && nextPos.x - r < box.maxPt.x &&
                nextPos.z + r > box.minPt.z && nextPos.z - r < box.maxPt.z)
            {
                // Try sliding along X or Z separately
                bool hitX = (m_playerPos.x + dx + r > box.minPt.x && m_playerPos.x + dx - r < box.maxPt.x &&
                             m_playerPos.z + r > box.minPt.z && m_playerPos.z - r < box.maxPt.z);
                if (hitX) nextPos.x = m_playerPos.x;
                bool hitZ = (nextPos.x + r > box.minPt.x && nextPos.x - r < box.maxPt.x &&
                             m_playerPos.z + dz + r > box.minPt.z && m_playerPos.z + dz - r < box.maxPt.z);
                if (hitZ) nextPos.z = m_playerPos.z;
            }
        }
        m_playerPos = nextPos;
        m_playerYaw = std::atan2(dx, dz);
        m_playerAnim = sprinting ? m_playerRun : m_playerWalk;
        m_playerAnimTime += dt * (sprinting ? 1.25f : 1.0f);
    }
    else
    {
        m_playerAnim = m_playerIdle;
        m_playerAnimTime += dt;
    }

    if (m_playerModel.IsLoaded())
        m_playerModel.UpdateAnimation(m_playerAnim, m_playerAnimTime);

    for (auto& e : m_entities)
    {
        if (e.isParked) continue;
        float ang = totalTime * e.speed + e.phase;
        float nx = e.orbitCenter.x + std::cos(ang) * e.orbitRadius;
        float nz = e.orbitCenter.y + std::sin(ang) * e.orbitRadius;
        float vx = -std::sin(ang) * e.orbitRadius * e.speed;
        float vz =  std::cos(ang) * e.orbitRadius * e.speed;
        e.pos = { nx, 0.0f, nz };
        e.yaw = std::atan2(vx, vz);
        e.animTime += dt;
    }
}

XMFLOAT3 CityWorld::ClampCameraPos(const XMFLOAT3& target, const XMFLOAT3& desiredCam) const
{
    XMFLOAT3 cam = desiredCam;
    cam.y = std::max(cam.y, 0.65f);

    // Raymarch 12 steps from target -> desiredCam to pull camera in front of buildings
    for (int i = 1; i <= 12; ++i)
    {
        float t = static_cast<float>(i) / 12.0f;
        float px = target.x + (cam.x - target.x) * t;
        float py = target.y + (cam.y - target.y) * t;
        float pz = target.z + (cam.z - target.z) * t;
        for (const auto& b : m_colliders)
        {
            if (px > b.minPt.x - 0.35f && px < b.maxPt.x + 0.35f &&
                py > b.minPt.y && py < b.maxPt.y + 0.35f &&
                pz > b.minPt.z - 0.35f && pz < b.maxPt.z + 0.35f)
            {
                float safeT = std::max(0.2f, t - 0.1f);
                return {
                    target.x + (cam.x - target.x) * safeT,
                    std::max(0.65f, target.y + (cam.y - target.y) * safeT),
                    target.z + (cam.z - target.z) * safeT
                };
            }
        }
    }
    return cam;
}

void CityWorld::Draw(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    ID3D11Buffer* boneCB,
    ID3D11ShaderResourceView* fallbackWhite,
    bool shadowPass)
{
    UINT stride = sizeof(PbrVertex);
    UINT offset = 0;

    // 1. Static PBR City Geometry
    for (const auto& d : m_staticDraws)
    {
        ObjectCB ocb = {};
        XMStoreFloat4x4(&ocb.world, d.world);
        XMStoreFloat4x4(&ocb.normalMatrix, XMMatrixTranspose(XMMatrixInverse(nullptr, d.world)));
        ocb.baseColorFactor = d.material.baseColorFactor;
        ocb.pbrFactors = {
            d.material.metallicFactor,
            d.material.roughnessFactor,
            d.material.normalSRV ? 1.0f : 0.0f,
            0.0f
        };
        ocb.texFlags = {
            d.material.baseColorSRV ? 1.0f : 0.0f,
            d.material.roughSRV ? 1.0f : 0.0f,
            d.material.uvScale,
            d.material.emissiveBoost
        };
        // Static city surfaces use Poly Haven DirectX-convention normal maps
        ocb.extraFlags = { d.material.normalSRV ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f };
        ctx->UpdateSubresource(objectCB, 0, nullptr, &ocb, 0, 0);

        if (!shadowPass)
        {
            ID3D11ShaderResourceView* srvs[3] = {
                d.material.baseColorSRV ? d.material.baseColorSRV.Get() : fallbackWhite,
                d.material.normalSRV ? d.material.normalSRV.Get() : fallbackWhite,
                d.material.roughSRV ? d.material.roughSRV.Get() : fallbackWhite
            };
            ctx->PSSetShaderResources(0, 3, srvs);
        }

        ID3D11Buffer* vb = d.vb.Get();
        ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
        ctx->IASetIndexBuffer(d.ib.Get(), DXGI_FORMAT_R32_UINT, 0);
        ctx->DrawIndexed(d.indexCount, 0, 0);
    }

    // 2. Player (soldier.glb)
    if (m_playerModel.IsLoaded())
    {
        // Soldier.glb faces -Z natively, rotate +PI so it faces movement direction
        XMMATRIX pw = XMMatrixRotationY(m_playerYaw + 3.14159265f) *
                      XMMatrixTranslation(m_playerPos.x, m_playerPos.y, m_playerPos.z);
        m_playerModel.Draw(ctx, objectCB, boneCB, pw, fallbackWhite, shadowPass);
    }

    // 3. Roaming Dinosaurs & Cars
    for (auto& e : m_entities)
    {
        if (!e.model || !e.model->IsLoaded()) continue;
        if (!e.isCar && !shadowPass && e.walkAnim >= 0)
            e.model->UpdateAnimation(e.walkAnim, e.animTime);

        // car_concept.glb has minY = -0.16; lift it so the tires rest on the asphalt
        const float drawY = e.pos.y + (e.isCar ? 0.16f : 0.0f);
        XMMATRIX ew = XMMatrixScaling(e.scale, e.scale, e.scale) *
                      XMMatrixRotationY(e.yaw) *
                      XMMatrixTranslation(e.pos.x, drawY, e.pos.z);
        e.model->Draw(ctx, objectCB, boneCB, ew, fallbackWhite, shadowPass);
    }
}
