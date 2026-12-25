#include "city_world.h"
#include "physics.h"
#include <algorithm>
#include <cmath>

static void AppendBoxGeometry(
    std::vector<PbrVertex>& verts,
    std::vector<uint32_t>& indices,
    const XMFLOAT3& center,
    const XMFLOAT3& size)
{
    float hx = size.x * 0.5f;
    float hy = size.y * 0.5f;
    float hz = size.z * 0.5f;

    struct Face { XMFLOAT3 n; XMFLOAT4 t; XMFLOAT3 p[4]; XMFLOAT2 uv[4]; };
    Face faces[6] = {
        { { 0, 1, 0 }, { 1, 0, 0, 1 },
          { { -hx, hy, -hz }, { hx, hy, -hz }, { hx, hy, hz }, { -hx, hy, hz } },
          { { 0, 0 }, { size.x * 0.25f, 0 }, { size.x * 0.25f, size.z * 0.25f }, { 0, size.z * 0.25f } } },
        { { 0, -1, 0 }, { 1, 0, 0, 1 },
          { { -hx, -hy, hz }, { hx, -hy, hz }, { hx, -hy, -hz }, { -hx, -hy, -hz } },
          { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } } },
        { { 0, 0, 1 }, { 1, 0, 0, 1 },
          { { -hx, -hy, hz }, { -hx, hy, hz }, { hx, hy, hz }, { hx, -hy, hz } },
          { { 0, 0 }, { 0, size.y * 0.25f }, { size.x * 0.25f, size.y * 0.25f }, { size.x * 0.25f, 0 } } },
        { { 0, 0, -1 }, { -1, 0, 0, 1 },
          { { hx, -hy, -hz }, { hx, hy, -hz }, { -hx, hy, -hz }, { -hx, -hy, -hz } },
          { { 0, 0 }, { 0, size.y * 0.25f }, { size.x * 0.25f, size.y * 0.25f }, { size.x * 0.25f, 0 } } },
        { { 1, 0, 0 }, { 0, 0, -1, 1 },
          { { hx, -hy, hz }, { hx, hy, hz }, { hx, hy, -hz }, { hx, -hy, -hz } },
          { { 0, 0 }, { 0, size.y * 0.25f }, { size.z * 0.25f, size.y * 0.25f }, { size.z * 0.25f, 0 } } },
        { { -1, 0, 0 }, { 0, 0, 1, 1 },
          { { -hx, -hy, -hz }, { -hx, hy, -hz }, { -hx, hy, hz }, { -hx, -hy, hz } },
          { { 0, 0 }, { 0, size.y * 0.25f }, { size.z * 0.25f, size.y * 0.25f }, { size.z * 0.25f, 0 } } }
    };

    for (const auto& f : faces)
    {
        uint32_t base = static_cast<uint32_t>(verts.size());
        for (int i = 0; i < 4; ++i)
        {
            PbrVertex v = {};
            v.pos = { center.x + f.p[i].x, center.y + f.p[i].y, center.z + f.p[i].z };
            v.normal = f.n;
            v.uv = f.uv[i];
            v.tangent = f.t;
            verts.push_back(v);
        }
        indices.push_back(base + 0); indices.push_back(base + 1); indices.push_back(base + 2);
        indices.push_back(base + 0); indices.push_back(base + 2); indices.push_back(base + 3);
    }
}

void CityWorld::AddBatchedBox(
    BucketBuild buckets[],
    StaticMatBucket bucket,
    const XMFLOAT3& center,
    const XMFLOAT3& size,
    bool addCollider)
{
    auto& b = buckets[static_cast<int>(bucket)];
    AppendBoxGeometry(b.verts, b.indices, center, size);
    if (addCollider)
    {
        AABB box;
        box.minPt = { center.x - size.x * 0.5f, center.y - size.y * 0.5f, center.z - size.z * 0.5f };
        box.maxPt = { center.x + size.x * 0.5f, center.y + size.y * 0.5f, center.z + size.z * 0.5f };
        m_colliders.push_back(box);
    }
}

void CityWorld::ResetGpuResources()
{
    for (auto& batch : m_batches)
    {
        batch.vb.Reset();
        batch.ib.Reset();
        batch.indexCount = 0;
        // batch.material holds copies of the material texture SRVs.
        batch.material.baseColorSRV.Reset();
        batch.material.normalSRV.Reset();
        batch.material.roughSRV.Reset();
    }
    for (auto& mat : m_materials)
    {
        mat.baseColorSRV.Reset();
        mat.normalSRV.Reset();
        mat.roughSRV.Reset();
    }
    m_unitBoxVB.Reset();
    m_unitBoxIB.Reset();
    m_unitBoxIdxCount = 0;
    m_skySRV.Reset();

    // Recreate the model objects so Load() starts from empty state (Load appends
    // primitives/nodes when called again on an already-loaded model).
    m_playerModel = GltfModel{};
    m_carModel = GltfModel{};
    m_dinoModels.clear();
    m_playerIdle = m_playerWalk = m_playerRun = -1;
}

bool CityWorld::Init(ID3D11Device* device, ID3D11DeviceContext* ctx, const AssetResolver& resolver, const GameplayState& gp)
{
    // Load Poly Haven 2K PBR textures (DirectX normal maps -> normalFlipY = true)
    auto loadPbrMat = [&](StaticMatBucket id, const std::string& prefix, float rough, float metal, float uvScale) {
        auto& m = m_materials[static_cast<int>(id)];
        m.baseColorSRV = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/" + prefix + "_diff.jpg"));
        m.normalSRV    = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/" + prefix + "_nor.jpg"));
        m.roughSRV     = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/" + prefix + "_rough.jpg"));
        m.roughnessFactor = rough;
        m.metallicFactor = metal;
        m.uvScale = uvScale;
        m.normalFlipY = true;
    };

    loadPbrMat(StaticMatBucket::Asphalt,  "asphalt",  0.88f, 0.0f, 1.0f);
    loadPbrMat(StaticMatBucket::Concrete, "concrete", 0.85f, 0.0f, 1.0f);
    loadPbrMat(StaticMatBucket::Brick,    "brick",    0.82f, 0.0f, 1.0f);
    loadPbrMat(StaticMatBucket::Grass,    "grass",    0.92f, 0.0f, 1.0f);
    loadPbrMat(StaticMatBucket::Bark,     "bark",     0.94f, 0.0f, 1.0f);

    // Transparent reflective storefront/skyscraper glass
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::Glass)];
        m.baseColorFactor = { 0.58f, 0.78f, 0.94f, 0.44f };
        m.metallicFactor = 0.25f;
        m.roughnessFactor = 0.08f;
        m.isTransparent = true;
        m.isGlass = true;
    }
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::Foliage)];
        m.baseColorFactor = { 0.22f, 0.46f, 0.19f, 1.0f };
        m.roughnessFactor = 0.88f;
    }
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::PaintWhite)];
        m.baseColorFactor = { 0.92f, 0.92f, 0.90f, 1.0f };
        m.roughnessFactor = 0.7f;
    }
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::PaintYellow)];
        m.baseColorFactor = { 0.95f, 0.76f, 0.14f, 1.0f };
        m.roughnessFactor = 0.65f;
    }
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::LampGlow)];
        m.baseColorFactor = { 1.0f, 0.92f, 0.68f, 1.0f };
        m.emissiveBoost = 3.2f;
        m.nightEmissive = true; // turns on brightly at dusk/night!
    }
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::LampPole)];
        m.baseColorFactor = { 0.18f, 0.20f, 0.23f, 1.0f };
        m.metallicFactor = 0.85f;
        m.roughnessFactor = 0.35f;
    }
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::ArenaStone)];
        m.baseColorSRV = m_materials[static_cast<int>(StaticMatBucket::Concrete)].baseColorSRV;
        m.normalSRV    = m_materials[static_cast<int>(StaticMatBucket::Concrete)].normalSRV;
        m.baseColorFactor = { 0.88f, 0.80f, 0.66f, 1.0f };
        m.roughnessFactor = 0.82f;
        m.normalFlipY = true;
    }
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::GoldAccent)];
        m.baseColorFactor = { 0.94f, 0.74f, 0.24f, 1.0f };
        m.metallicFactor = 0.75f;
        m.roughnessFactor = 0.28f;
    }

    m_skySRV = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/sky_equirect.jpg"));

    // Build unit box for dynamic props
    {
        std::vector<PbrVertex> v;
        std::vector<uint32_t> idx;
        AppendBoxGeometry(v, idx, { 0, 0, 0 }, { 1, 1, 1 });
        m_unitBoxIdxCount = static_cast<uint32_t>(idx.size());
        D3D11_BUFFER_DESC vbd = { static_cast<UINT>(v.size() * sizeof(PbrVertex)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };
        D3D11_SUBRESOURCE_DATA vi = { v.data(), 0, 0 };
        device->CreateBuffer(&vbd, &vi, &m_unitBoxVB);
        D3D11_BUFFER_DESC ibd = { static_cast<UINT>(idx.size() * sizeof(uint32_t)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0 };
        D3D11_SUBRESOURCE_DATA ii = { idx.data(), 0, 0 };
        device->CreateBuffer(&ibd, &ii, &m_unitBoxIB);
    }

    // ================================================================
    // BUILD BATCHED MULTI-BLOCK CITY GEOMETRY
    // ================================================================
    BucketBuild buckets[static_cast<int>(StaticMatBucket::Count)];
    m_colliders.clear();

    // Base ground & Dinosaur Park Plaza
    AddBatchedBox(buckets, StaticMatBucket::Asphalt, { 0, -0.25f, 0 }, { 240.0f, 0.5f, 240.0f }, false);
    AddBatchedBox(buckets, StaticMatBucket::Grass,   { 0, 0.02f, 0 },  { 36.0f, 0.06f, 36.0f }, false);
    AddBatchedBox(buckets, StaticMatBucket::Concrete,{ 0, 0.04f, 0 },  { 8.0f, 0.12f, 8.0f }, false); // central fountain plaza

    // Sidewalks framing the central park & outer blocks
    AddBatchedBox(buckets, StaticMatBucket::Concrete, { 0, 0.07f,  20.0f }, { 42.0f, 0.14f, 4.0f }, false);
    AddBatchedBox(buckets, StaticMatBucket::Concrete, { 0, 0.07f, -20.0f }, { 42.0f, 0.14f, 4.0f }, false);
    AddBatchedBox(buckets, StaticMatBucket::Concrete, {  20.0f, 0.07f, 0 }, { 4.0f, 0.14f, 42.0f }, false);
    AddBatchedBox(buckets, StaticMatBucket::Concrete, { -20.0f, 0.07f, 0 }, { 4.0f, 0.14f, 42.0f }, false);

    // Road lane markings
    for (float p = -100.0f; p <= 100.0f; p += 10.0f)
    {
        if (std::fabs(p) > 25.0f)
        {
            AddBatchedBox(buckets, StaticMatBucket::PaintYellow, { p, 0.015f,  28.0f }, { 4.5f, 0.02f, 0.25f }, false);
            AddBatchedBox(buckets, StaticMatBucket::PaintYellow, { p, 0.015f, -28.0f }, { 4.5f, 0.02f, 0.25f }, false);
            AddBatchedBox(buckets, StaticMatBucket::PaintYellow, {  28.0f, 0.015f, p }, { 0.25f, 0.02f, 4.5f }, false);
            AddBatchedBox(buckets, StaticMatBucket::PaintYellow, { -28.0f, 0.015f, p }, { 0.25f, 0.02f, 4.5f }, false);
        }
    }
    // Crosswalks
    for (float s = -2.4f; s <= 2.4f; s += 1.2f)
    {
        AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { s, 0.015f,  28.0f }, { 0.55f, 0.02f, 5.2f }, false);
        AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { s, 0.015f, -28.0f }, { 0.55f, 0.02f, 5.2f }, false);
        AddBatchedBox(buckets, StaticMatBucket::PaintWhite, {  28.0f, 0.015f, s }, { 5.2f, 0.02f, 0.55f }, false);
        AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { -28.0f, 0.015f, s }, { 5.2f, 0.02f, 0.55f }, false);
    }

    // 3 Shops with glass storefronts & gold signs
    struct ShopBuilding { float x, z; };
    ShopBuilding shopBldgs[3] = {
        { -20.0f,  26.0f }, // Dino Mart
        {  22.0f,  26.0f }, // Armor Forge
        { -20.0f, -26.0f }  // Tool & Saddle Shop
    };
    for (const auto& sb : shopBldgs)
    {
        AddBatchedBox(buckets, StaticMatBucket::Brick,      { sb.x, 3.5f, sb.z }, { 11.0f, 7.0f, 8.0f }, true);
        AddBatchedBox(buckets, StaticMatBucket::Glass,      { sb.x, 2.2f, sb.z + (sb.z > 0 ? -4.08f : 4.08f) }, { 7.5f, 3.2f, 0.16f }, false);
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { sb.x, 4.6f, sb.z + (sb.z > 0 ? -4.2f : 4.2f) }, { 8.4f, 0.8f, 0.35f }, false);
    }

    // 2 Quest Boards
    for (int i = 0; i < 2; ++i)
    {
        XMFLOAT3 qp = gp.questBoardPos[i];
        AddBatchedBox(buckets, StaticMatBucket::Bark,       { qp.x, 1.5f, qp.z }, { 2.4f, 2.2f, 0.35f }, true);
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { qp.x, 2.7f, qp.z }, { 2.6f, 0.35f, 0.45f }, false);
    }

    // City skyline buildings across outer blocks (leaving room for Arena at (-68,-68) and House Plot at (46,34))
    struct Bldg { float x, z, w, h, d; bool brick; };
    Bldg bldgs[] = {
        { -52,  46, 18, 22, 16, true  }, { -26,  52, 16, 30, 14, false }, {   4,  52, 18, 20, 16, true  },
        {  72,  48, 20, 28, 18, false }, {  74,  12, 16, 24, 18, true  }, {  74, -22, 18, 34, 16, false },
        {  54, -56, 20, 26, 18, true  }, {  16, -54, 18, 32, 16, false }, { -18, -54, 16, 22, 16, true  },
        { -74,  18, 18, 28, 18, false }, { -74, -18, 18, 24, 16, true  }, {  52,  -4, 14, 18, 14, true  }
    };
    for (const auto& b : bldgs)
    {
        AddBatchedBox(buckets, b.brick ? StaticMatBucket::Brick : StaticMatBucket::Concrete,
            { b.x, b.h * 0.5f, b.z }, { b.w, b.h, b.d }, true);
        // Reflective glass curtain bands on upper floors
        for (float y = 5.0f; y < b.h - 2.0f; y += 5.0f)
        {
            AddBatchedBox(buckets, StaticMatBucket::Glass, { b.x, y, b.z }, { b.w + 0.14f, 1.8f, b.d + 0.14f }, false);
        }
    }

    // 4x Colosseum Dinosaur Battle Arena at (-68, 0, -68)
    {
        XMFLOAT3 ac = gp.arenaCenter;
        float ar = gp.arenaRadius;
        AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { ac.x, 0.05f, ac.z }, { ar * 2.0f, 0.1f, ar * 2.0f }, false);
        const int segs = 16;
        for (int i = 0; i < segs; ++i)
        {
            float ang = (static_cast<float>(i) / segs) * 6.2831853f;
            // Leave wide entrance archway facing NE (angle ~ 0.78 rad)
            if (i == 2) continue;
            float wx = ac.x + std::cos(ang) * ar;
            float wz = ac.z + std::sin(ang) * ar;
            // Tiered stadium wall + upper stands
            AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { wx, 4.5f, wz }, { 9.5f, 9.0f, 4.5f }, true);
            AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { wx, 9.3f, wz }, { 9.8f, 0.7f, 4.8f }, false);
        }
    }

    // Streetlights along main avenues (emissive turns on at dusk/night)
    for (float p = -64.0f; p <= 64.0f; p += 32.0f)
    {
        XMFLOAT2 lampPts[2] = { { p, 22.5f }, { p, -22.5f } };
        for (const auto& lp : lampPts)
        {
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { lp.x, 3.2f, lp.y }, { 0.25f, 6.4f, 0.25f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampGlow, { lp.x, 6.5f, lp.y }, { 0.85f, 0.4f, 0.85f }, false);
        }
    }

    // Bake all static buckets into GPU buffers (~13 draw calls total!)
    for (int i = 0; i < static_cast<int>(StaticMatBucket::Count); ++i)
    {
        m_batches[i].material = m_materials[i];
        auto& b = buckets[i];
        if (b.verts.empty() || b.indices.empty()) continue;

        m_batches[i].indexCount = static_cast<uint32_t>(b.indices.size());
        D3D11_BUFFER_DESC vbd = { static_cast<UINT>(b.verts.size() * sizeof(PbrVertex)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };
        D3D11_SUBRESOURCE_DATA vi = { b.verts.data(), 0, 0 };
        device->CreateBuffer(&vbd, &vi, &m_batches[i].vb);

        D3D11_BUFFER_DESC ibd = { static_cast<UINT>(b.indices.size() * sizeof(uint32_t)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0 };
        D3D11_SUBRESOURCE_DATA ii = { b.indices.data(), 0, 0 };
        device->CreateBuffer(&ibd, &ii, &m_batches[i].ib);
    }

    // ================================================================
    // LOAD GLB MODELS VIA AssetResolver (Wi-Fi content override ready!)
    // ================================================================
    m_playerModel.Load(device, ctx, resolver.Resolve("models/soldier.glb"));
    m_playerIdle = m_playerModel.FindAnimation("idle");
    m_playerWalk = m_playerModel.FindAnimation("walk");
    m_playerRun  = m_playerModel.FindAnimation("run");

    m_carModel.Load(device, ctx, resolver.Resolve("models/car_concept.glb"));

    for (const auto& sp : gp.species)
    {
        if (m_dinoModels.find(sp.modelRelPath) == m_dinoModels.end())
        {
            auto mdl = std::make_unique<GltfModel>();
            mdl->Load(device, ctx, resolver.Resolve(sp.modelRelPath));
            m_dinoModels[sp.modelRelPath] = std::move(mdl);
        }
    }

    // ================================================================
    // TRAFFIC CARS (looping around central avenues; brake cleanly for players & dinos)
    // ================================================================
    m_cars.clear();
    std::vector<XMFLOAT2> outerLoop = { { -28, 28 }, { 28, 28 }, { 28, -28 }, { -28, -28 } };
    std::vector<XMFLOAT2> outerLoopRev = { { -31, -31 }, { 31, -31 }, { 31, 31 }, { -31, 31 } };
    XMFLOAT4 carTints[4] = {
        { 1.0f, 1.0f, 1.0f, 1.0f },
        { 0.72f, 0.85f, 1.05f, 1.0f },
        { 0.85f, 0.96f, 0.82f, 1.0f },
        { 1.05f, 0.92f, 0.72f, 1.0f }
    };
    for (int i = 0; i < 4; ++i)
    {
        TrafficCar c;
        c.waypoints = (i % 2 == 0) ? outerLoop : outerLoopRev;
        c.nextWp = static_cast<size_t>(i % 4);
        c.pos = { c.waypoints[c.nextWp].x, 0.16f, c.waypoints[c.nextWp].y }; // +0.16m tire flush!
        c.maxSpeed = 7.5f + i * 0.7f;
        c.currentSpeed = c.maxSpeed * 0.5f;
        c.tint = carTints[i];
        m_cars.push_back(std::move(c));
    }

    // ================================================================
    // SIDEWALK PEDESTRIANS (strictly on sidewalks & crosswalks)
    // ================================================================
    m_peds.clear();
    std::vector<XMFLOAT2> sidewalkLoop = { { -20, 20 }, { 20, 20 }, { 20, -20 }, { -20, -20 } };
    for (int i = 0; i < 6; ++i)
    {
        SidewalkPedestrian ped;
        ped.waypoints = sidewalkLoop;
        ped.nextWp = static_cast<size_t>(i % 4);
        float frac = static_cast<float>(i) / 6.0f;
        ped.pos = { sidewalkLoop[ped.nextWp].x * (1.0f - frac * 0.25f), 0.14f, sidewalkLoop[ped.nextWp].y };
        ped.speed = 1.6f + (i % 3) * 0.25f;
        ped.tint = { 0.75f + (i % 3) * 0.12f, 0.75f + ((i + 1) % 3) * 0.12f, 0.85f, 1.0f };
        m_peds.push_back(std::move(ped));
    }

    return true;
}

GltfModel* CityWorld::GetSpeciesModel(const GameplayState& gp, int speciesIdx)
{
    if (gp.species.empty()) return nullptr;
    int idx = std::clamp(speciesIdx, 0, static_cast<int>(gp.species.size()) - 1);
    auto it = m_dinoModels.find(gp.species[idx].modelRelPath);
    return (it != m_dinoModels.end()) ? it->second.get() : nullptr;
}

void CityWorld::UpdateAI(float dt, float /*totalTime*/, const GameplayState& gp, int activePlayers)
{
    // 1. Traffic Cars with forward collision avoidance (STOP cleanly for players, dinos, and other cars!)
    for (size_t ci = 0; ci < m_cars.size(); ++ci)
    {
        auto& car = m_cars[ci];
        if (car.waypoints.empty()) continue;

        XMFLOAT2 wp = car.waypoints[car.nextWp];
        float dx = wp.x - car.pos.x;
        float dz = wp.y - car.pos.z;
        float dist = std::sqrt(dx * dx + dz * dz);
        if (dist < 2.2f)
        {
            car.nextWp = (car.nextWp + 1) % car.waypoints.size();
            wp = car.waypoints[car.nextWp];
            dx = wp.x - car.pos.x;
            dz = wp.y - car.pos.z;
            dist = std::sqrt(dx * dx + dz * dz);
        }

        float desiredYaw = std::atan2(dx, dz);
        float diff = desiredYaw - car.yaw;
        while (diff > 3.14159f) diff -= 6.28318f;
        while (diff < -3.14159f) diff += 6.28318f;
        car.yaw += diff * std::min(1.0f, 5.0f * dt);

        bool obstacleAhead = false;
        for (int pi = 0; pi < activePlayers; ++pi)
        {
            if (physics::IsInForwardBox(car.pos, car.yaw, 9.0f, 2.2f, gp.players[pi].pos, 1.0f))
                obstacleAhead = true;
            for (const auto& d : gp.players[pi].dinos)
            {
                if (!d.isEgg && physics::IsInForwardBox(car.pos, car.yaw, 10.0f, 2.6f, d.pos, 1.8f))
                    obstacleAhead = true;
            }
        }
        for (const auto& wd : gp.wildDinos)
        {
            if (!wd.tamed && physics::IsInForwardBox(car.pos, car.yaw, 10.0f, 2.6f, wd.pos, 1.8f))
                obstacleAhead = true;
        }
        for (size_t cj = 0; cj < m_cars.size(); ++cj)
        {
            if (ci != cj && physics::IsInForwardBox(car.pos, car.yaw, 8.5f, 2.2f, m_cars[cj].pos, 2.0f))
                obstacleAhead = true;
        }

        float targetSpeed = obstacleAhead ? 0.0f : car.maxSpeed;
        float accel = obstacleAhead ? 20.0f : 5.5f;
        if (car.currentSpeed < targetSpeed)
            car.currentSpeed = std::min(targetSpeed, car.currentSpeed + accel * dt);
        else
            car.currentSpeed = std::max(targetSpeed, car.currentSpeed - accel * dt);

        car.pos.x += std::sin(car.yaw) * car.currentSpeed * dt;
        car.pos.z += std::cos(car.yaw) * car.currentSpeed * dt;
        car.pos.y = 0.16f;
    }

    // 2. Sidewalk Pedestrians (strictly on sidewalks)
    for (auto& ped : m_peds)
    {
        if (ped.waypoints.empty()) continue;
        XMFLOAT2 wp = ped.waypoints[ped.nextWp];
        float dx = wp.x - ped.pos.x;
        float dz = wp.y - ped.pos.z;
        float dist = std::sqrt(dx * dx + dz * dz);
        if (dist < 1.0f)
        {
            ped.nextWp = (ped.nextWp + 1) % ped.waypoints.size();
            wp = ped.waypoints[ped.nextWp];
            dx = wp.x - ped.pos.x;
            dz = wp.y - ped.pos.z;
            dist = std::sqrt(dx * dx + dz * dz);
        }
        if (dist > 0.01f)
        {
            ped.yaw = std::atan2(dx, dz);
            ped.pos.x += (dx / dist) * ped.speed * dt;
            ped.pos.z += (dz / dist) * ped.speed * dt;
        }
        ped.animTime += dt;
    }
}

void CityWorld::DrawUnitBox(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    ID3D11ShaderResourceView* fallbackWhite,
    const XMMATRIX& world,
    const PbrMaterial& mat,
    bool shadowPass) const
{
    ObjectCB ocb = {};
    XMStoreFloat4x4(&ocb.world, world);
    XMStoreFloat4x4(&ocb.normalMatrix, XMMatrixTranspose(XMMatrixInverse(nullptr, world)));
    ocb.baseColorFactor = mat.baseColorFactor;
    ocb.pbrFactors = { mat.metallicFactor, mat.roughnessFactor, mat.normalSRV ? 1.0f : 0.0f, 0.0f };
    ocb.texFlags = { mat.baseColorSRV ? 1.0f : 0.0f, mat.roughSRV ? 1.0f : 0.0f, mat.uvScale, mat.emissiveBoost };
    ocb.extraFlags = { mat.normalFlipY ? 1.0f : 0.0f, mat.isGlass ? 1.0f : 0.0f, mat.alphaCutoff, mat.nightEmissive ? 1.0f : 0.0f };
    ctx->UpdateSubresource(objectCB, 0, nullptr, &ocb, 0, 0);

    if (!shadowPass)
    {
        ID3D11ShaderResourceView* srvs[3] = {
            mat.baseColorSRV ? mat.baseColorSRV.Get() : fallbackWhite,
            mat.normalSRV ? mat.normalSRV.Get() : fallbackWhite,
            mat.roughSRV ? mat.roughSRV.Get() : fallbackWhite
        };
        ctx->PSSetShaderResources(0, 3, srvs);
    }

    UINT stride = sizeof(PbrVertex), offset = 0;
    ID3D11Buffer* vb = m_unitBoxVB.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetIndexBuffer(m_unitBoxIB.Get(), DXGI_FORMAT_R32_UINT, 0);
    ctx->DrawIndexed(m_unitBoxIdxCount, 0, 0);
}

void CityWorld::Draw(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    ID3D11Buffer* boneCB,
    ID3D11ShaderResourceView* fallbackWhite,
    const GameplayState& gp,
    int activePlayers,
    bool shadowPass,
    bool transparentPass)
{
    UINT stride = sizeof(PbrVertex), offset = 0;

    // 1. Batched Static City Meshes (~12 opaque + 1 glass draw call!)
    for (int i = 0; i < static_cast<int>(StaticMatBucket::Count); ++i)
    {
        const auto& batch = m_batches[i];
        if (!batch.vb || batch.indexCount == 0) continue;
        if (shadowPass && batch.material.isTransparent) continue;
        if (!shadowPass && batch.material.isTransparent != transparentPass) continue;

        ObjectCB ocb = {};
        XMStoreFloat4x4(&ocb.world, XMMatrixIdentity());
        XMStoreFloat4x4(&ocb.normalMatrix, XMMatrixIdentity());
        ocb.baseColorFactor = batch.material.baseColorFactor;
        ocb.pbrFactors = { batch.material.metallicFactor, batch.material.roughnessFactor, batch.material.normalSRV ? 1.0f : 0.0f, 0.0f };
        ocb.texFlags = { batch.material.baseColorSRV ? 1.0f : 0.0f, batch.material.roughSRV ? 1.0f : 0.0f, batch.material.uvScale, batch.material.emissiveBoost };
        ocb.extraFlags = { batch.material.normalFlipY ? 1.0f : 0.0f, batch.material.isGlass ? 1.0f : 0.0f, batch.material.alphaCutoff, batch.material.nightEmissive ? 1.0f : 0.0f };
        ctx->UpdateSubresource(objectCB, 0, nullptr, &ocb, 0, 0);

        if (!shadowPass)
        {
            ID3D11ShaderResourceView* srvs[3] = {
                batch.material.baseColorSRV ? batch.material.baseColorSRV.Get() : fallbackWhite,
                batch.material.normalSRV ? batch.material.normalSRV.Get() : fallbackWhite,
                batch.material.roughSRV ? batch.material.roughSRV.Get() : fallbackWhite
            };
            ctx->PSSetShaderResources(0, 3, srvs);
        }

        ID3D11Buffer* vb = batch.vb.Get();
        ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
        ctx->IASetIndexBuffer(batch.ib.Get(), DXGI_FORMAT_R32_UINT, 0);
        ctx->DrawIndexed(batch.indexCount, 0, 0);
    }

    // 2. Dynamic Props (Opaque pass / Shadow pass)
    if (!transparentPass)
    {
        // Gatherable Trees & Minerals
        for (const auto& r : gp.resources)
        {
            if (r.remaining <= 0) continue;
            if (!r.isMineral)
            {
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.7f, 3.6f, 0.7f) * XMMatrixTranslation(r.pos.x, 1.8f, r.pos.z), m_materials[static_cast<int>(StaticMatBucket::Bark)], shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(3.0f, 2.8f, 3.0f) * XMMatrixTranslation(r.pos.x, 4.4f, r.pos.z), m_materials[static_cast<int>(StaticMatBucket::Foliage)], shadowPass);
            }
            else
            {
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.6f, 1.3f, 1.6f) * XMMatrixTranslation(r.pos.x, 0.65f, r.pos.z), m_materials[static_cast<int>(StaticMatBucket::GoldAccent)], shadowPass);
            }
        }

        // Hidden Eggs
        for (const auto& eg : gp.eggs)
        {
            if (eg.collected) continue;
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.65f, 0.85f, 0.65f) * XMMatrixTranslation(eg.pos.x, 0.45f, eg.pos.z), m_materials[static_cast<int>(StaticMatBucket::GoldAccent)], shadowPass);
        }

        // Buildable Player House Plot (stages 0..3)
        int hLvl = gp.players[0].houseLevel;
        XMFLOAT3 hp = gp.housePlotPos;
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(10.0f, 0.2f, 10.0f) * XMMatrixTranslation(hp.x, 0.1f, hp.z), m_materials[static_cast<int>(StaticMatBucket::Concrete)], shadowPass);
        if (hLvl >= 1)
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(8.0f, 3.6f, 8.0f) * XMMatrixTranslation(hp.x, 1.9f, hp.z), m_materials[static_cast<int>(StaticMatBucket::Brick)], shadowPass);
        if (hLvl >= 2)
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(9.0f, 0.9f, 9.0f) * XMMatrixTranslation(hp.x, 4.1f, hp.z), m_materials[static_cast<int>(StaticMatBucket::Bark)], shadowPass);
        if (hLvl >= 3)
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(6.0f, 3.2f, 6.0f) * XMMatrixTranslation(hp.x, 6.0f, hp.z), m_materials[static_cast<int>(StaticMatBucket::GoldAccent)], shadowPass);
    }

    // 3. Traffic Cars (supports both opaque body and transparent glass windshield passes!)
    if (m_carModel.IsLoaded())
    {
        for (const auto& car : m_cars)
        {
            XMMATRIX w = XMMatrixScaling(1.0f, 1.0f, 1.0f) * XMMatrixRotationY(car.yaw) * XMMatrixTranslation(car.pos.x, car.pos.y, car.pos.z);
            m_carModel.Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, car.tint);
        }
    }

    // 4. Sidewalk Pedestrians
    if (m_playerModel.IsLoaded())
    {
        for (const auto& ped : m_peds)
        {
            m_playerModel.UpdateAnimation(m_playerWalk >= 0 ? m_playerWalk : 0, ped.animTime);
            XMMATRIX w = XMMatrixRotationY(ped.yaw + 3.14159f) * XMMatrixTranslation(ped.pos.x, ped.pos.y, ped.pos.z);
            m_playerModel.Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, ped.tint);
        }
    }

    // 5. Wild Dinosaurs
    for (const auto& wd : gp.wildDinos)
    {
        if (wd.tamed) continue;
        GltfModel* mdl = GetSpeciesModel(gp, wd.speciesIdx);
        if (!mdl || !mdl->IsLoaded()) continue;
        const auto& sp = gp.species[std::clamp(wd.speciesIdx, 0, static_cast<int>(gp.species.size()) - 1)];
        int anim = mdl->FindAnimation("walk");
        mdl->UpdateAnimation(anim, wd.animTime);
        float sc = sp.targetHeight / 3.5f;
        XMMATRIX w = XMMatrixScaling(sc, sc, sc) * XMMatrixRotationY(wd.yaw) * XMMatrixTranslation(wd.pos.x, 0.0f, wd.pos.z);
        mdl->Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, { sp.tint.x, sp.tint.y, sp.tint.z, 1.0f });
    }

    // 6. Active Players + Owned Dinosaurs + Active Arena NPC Opponent
    XMFLOAT4 playerTints[4] = {
        { 1.0f, 1.0f, 1.0f, 1.0f },
        { 0.78f, 0.92f, 1.15f, 1.0f },
        { 0.82f, 1.12f, 0.82f, 1.0f },
        { 1.15f, 0.86f, 0.78f, 1.0f }
    };
    for (int pi = 0; pi < activePlayers; ++pi)
    {
        const auto& p = gp.players[pi];
        if (m_playerModel.IsLoaded())
        {
            int anim = p.isMoving ? (m_playerWalk >= 0 ? m_playerWalk : 0) : (m_playerIdle >= 0 ? m_playerIdle : 0);
            m_playerModel.UpdateAnimation(anim, p.animTime);
            float riderLift = (p.ridingDinoIdx >= 0) ? 1.85f : 0.0f;
            XMMATRIX w = XMMatrixRotationY(p.yaw + 3.14159f) * XMMatrixTranslation(p.pos.x, p.pos.y + riderLift, p.pos.z);
            m_playerModel.Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, playerTints[pi]);
        }

        // Owned dinosaurs
        for (const auto& d : p.dinos)
        {
            if (d.isEgg)
            {
                if (!transparentPass)
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.55f, 0.75f, 0.55f) * XMMatrixTranslation(d.pos.x, 0.38f, d.pos.z), m_materials[static_cast<int>(StaticMatBucket::GoldAccent)], shadowPass);
                continue;
            }
            GltfModel* mdl = GetSpeciesModel(gp, d.speciesIdx);
            if (!mdl || !mdl->IsLoaded()) continue;
            const auto& sp = gp.species[std::clamp(d.speciesIdx, 0, static_cast<int>(gp.species.size()) - 1)];
            int anim = mdl->FindAnimation("walk");
            mdl->UpdateAnimation(anim, d.animTime);
            float sc = gp.GetDinoEffectiveHeight(d) / 3.5f;
            XMFLOAT4 tint = { sp.tint.x, sp.tint.y, sp.tint.z, 1.0f };
            if (d.armorTier > 0) { tint.x *= 1.08f; tint.y *= 1.04f; tint.z *= 0.96f; }
            XMMATRIX w = XMMatrixScaling(sc, sc, sc) * XMMatrixRotationY(d.yaw) * XMMatrixTranslation(d.pos.x, 0.0f, d.pos.z);
            mdl->Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, tint);
        }

        // Active Arena NPC opponent
        // LOCAL PVP (arenaBattleType == 1) spawns no NPC opponent.
        if (p.arenaActive && p.arenaBattleType != 1)
        {
            GltfModel* mdl = GetSpeciesModel(gp, p.arenaNpcSpeciesIdx);
            if (mdl && mdl->IsLoaded())
            {
                const auto& sp = gp.species[std::clamp(p.arenaNpcSpeciesIdx, 0, static_cast<int>(gp.species.size()) - 1)];
                mdl->UpdateAnimation(mdl->FindAnimation("walk"), p.animTime);
                float sc = sp.targetHeight / 3.3f;
                XMMATRIX w = XMMatrixScaling(sc, sc, sc) * XMMatrixRotationY(p.arenaNpcYaw) * XMMatrixTranslation(p.arenaNpcPos.x, 0.0f, p.arenaNpcPos.z);
                mdl->Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, { 1.15f, 0.78f, 0.75f, 1.0f });
            }
        }
    }
}
