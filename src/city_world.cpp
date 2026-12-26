#include "city_world.h"
#include "mini_json.h"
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
        // DirectX 11 LH with FrontCounterClockwise = FALSE expects CW outward winding.
        indices.push_back(base + 0); indices.push_back(base + 2); indices.push_back(base + 1);
        indices.push_back(base + 0); indices.push_back(base + 3); indices.push_back(base + 2);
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
    m_eggModel = GltfModel{};
    m_dinoModels.clear();
    m_playerIdle = m_playerWalk = m_playerRun = m_playerRide = -1;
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
    loadPbrMat(StaticMatBucket::Grass,    "grass",    0.92f, 0.0f, -0.34f); // negative uvScale = grass: larger tiles + macro variation in pbr.hlsl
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
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::Water)];
        m.baseColorFactor = { 0.14f, 0.46f, 0.62f, 0.88f };
        m.metallicFactor = 0.22f;
        m.roughnessFactor = 0.12f;
    }
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::RedAccent)];
        m.baseColorFactor = { 0.86f, 0.16f, 0.16f, 1.0f };
        m.metallicFactor = 0.25f;
        m.roughnessFactor = 0.38f;
    }

    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::SatelliteGround)];
        m.baseColorSRV = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/okc_satellite.jpg"));
        m.baseColorFactor = { 1.0f, 1.0f, 1.0f, 1.0f };
        m.metallicFactor = 0.0f;
        m.roughnessFactor = 0.94f;
        m.uvScale = 1.0f;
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

    // ================================================================
    // REAL OKLAHOMA CITY 3D WORLD (1000m x 1000m, aligned 1:1 with okc_satellite.jpg!)
    // ================================================================
    // Subtle outer apron slightly below y=0 outside the 1000m x 1000m satellite map
    AddBatchedBox(buckets, StaticMatBucket::Asphalt, { 0, -0.35f, 0 }, { 1120.0f, 0.5f, 1120.0f }, false);
    {
        auto& sb = buckets[static_cast<int>(StaticMatBucket::SatelliteGround)];
        const float halfW = 500.0f;
        uint32_t base = static_cast<uint32_t>(sb.verts.size());
        const XMFLOAT3 pts[4] = {
            { -halfW, 0.0f, -halfW },
            {  halfW, 0.0f, -halfW },
            {  halfW, 0.0f,  halfW },
            { -halfW, 0.0f,  halfW }
        };
        const XMFLOAT2 uvs[4] = {
            { 0.0f, 0.0f },
            { 1.0f, 0.0f },
            { 1.0f, 1.0f },
            { 0.0f, 1.0f }
        };
        for (int i = 0; i < 4; ++i)
        {
            PbrVertex v = {};
            v.pos = pts[i];
            v.normal = { 0.0f, 1.0f, 0.0f };
            v.uv = uvs[i];
            v.tangent = { 1.0f, 0.0f, 0.0f, 1.0f };
            sb.verts.push_back(v);
        }
        sb.indices.push_back(base + 0); sb.indices.push_back(base + 2); sb.indices.push_back(base + 1);
        sb.indices.push_back(base + 0); sb.indices.push_back(base + 3); sb.indices.push_back(base + 2);
    }

    // Major OKC Arterials (Broadway Ave, Sheridan Ave, Robinson Ave, I-40 / I-35 corridors)
    const float okcAvenues[] = { -360.0f, -240.0f, -120.0f, 0.0f, 120.0f, 240.0f, 360.0f };
    for (float av : okcAvenues)
    {
        for (float p = -450.0f; p <= 450.0f; p += 20.0f)
        {
            AddBatchedBox(buckets, StaticMatBucket::PaintYellow, { p, 0.015f, av }, { 6.0f, 0.02f, 0.28f }, false);
            AddBatchedBox(buckets, StaticMatBucket::PaintYellow, { av, 0.015f, p }, { 0.28f, 0.02f, 6.0f }, false);
        }
    }

    // 1. DEVON TOWER (-275, -305): Iconic ~145m tapering faceted silver-blue glass skyscraper!
    {
        float x = gp.devonTowerPos.x, z = gp.devonTowerPos.z;
        AddBatchedBox(buckets, StaticMatBucket::Concrete,   { x, 0.25f, z },  { 46.0f, 0.5f, 46.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Concrete,   { x, 6.0f, z },   { 36.0f, 12.0f, 32.0f }, true);
        AddBatchedBox(buckets, StaticMatBucket::Glass,      { x, 38.0f, z },  { 28.0f, 54.0f, 24.0f }, true);
        AddBatchedBox(buckets, StaticMatBucket::Glass,      { x, 84.0f, z },  { 23.0f, 42.0f, 19.5f }, true);
        AddBatchedBox(buckets, StaticMatBucket::Glass,      { x, 122.0f, z }, { 17.5f, 36.0f, 15.0f }, true);
        AddBatchedBox(buckets, StaticMatBucket::LampGlow,   { x, 143.0f, z }, { 15.0f, 6.0f, 12.5f }, false);
        for (float fx : { -12.0f, 0.0f, 12.0f })
            AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { x + fx, 72.0f, z + 12.2f }, { 0.8f, 134.0f, 0.7f }, false);
    }

    // 2. MYRIAD BOTANICAL GARDENS & CRYSTAL BRIDGE (-305, -155)
    {
        float x = gp.myriadPos.x, z = gp.myriadPos.z;
        AddBatchedBox(buckets, StaticMatBucket::Grass,      { x, 0.03f, z }, { 76.0f, 0.08f, 72.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Water,      { x, 0.09f, z + 10.0f }, { 38.0f, 0.10f, 22.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Glass,      { x, 6.5f, z + 10.0f }, { 34.0f, 10.5f, 11.5f }, true);
        AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { x, 12.0f, z + 10.0f }, { 35.0f, 0.6f, 12.0f }, false);
        for (float rx = -14.0f; rx <= 14.0f; rx += 7.0f)
            AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { x + rx, 6.5f, z + 10.0f }, { 0.55f, 11.2f, 12.2f }, false);
    }

    // 3. SCISSORTAIL PARK & SKYDANCE BRIDGE (-195, 140 / -195, 195)
    {
        float x = gp.scissortailPos.x, z = gp.scissortailPos.z;
        AddBatchedBox(buckets, StaticMatBucket::Grass,      { x, 0.03f, z }, { 96.0f, 0.08f, 92.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Water,      { x - 18.0f, 0.08f, z - 12.0f }, { 32.0f, 0.08f, 20.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Concrete,   { x + 16.0f, 1.0f, z - 14.0f }, { 22.0f, 2.0f, 14.0f }, true);
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { x + 16.0f, 7.5f, z - 14.0f }, { 24.0f, 0.7f, 15.0f }, false);
        float bx = x, bz = 195.0f;
        AddBatchedBox(buckets, StaticMatBucket::Concrete,   { bx, 4.5f, bz }, { 12.0f, 0.8f, 52.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { bx - 5.0f, 14.0f, bz }, { 1.4f, 20.0f, 38.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { bx + 5.0f, 18.0f, bz - 4.0f }, { 1.4f, 28.0f, 30.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::LampGlow,   { bx, 28.5f, bz - 4.0f }, { 12.5f, 1.2f, 4.0f }, false);
    }

    // 4. BRICKTOWN & BRICKTOWN CANAL (272, -60)
    {
        float x = gp.bricktownPos.x, z = gp.bricktownPos.z;
        AddBatchedBox(buckets, StaticMatBucket::Water,      { x, 0.06f, z }, { 16.0f, 0.12f, 210.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Concrete,   { x - 11.0f, 0.35f, z }, { 6.0f, 0.7f, 212.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Concrete,   { x + 11.0f, 0.35f, z }, { 6.0f, 0.7f, 212.0f }, false);
        for (float bz : { z - 58.0f, z, z + 58.0f })
        {
            AddBatchedBox(buckets, StaticMatBucket::Brick,      { x, 1.2f, bz }, { 26.0f, 0.7f, 7.5f }, false);
            AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { x, 2.2f, bz - 3.6f }, { 26.0f, 0.5f, 0.4f }, false);
            AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { x, 2.2f, bz + 3.6f }, { 26.0f, 0.5f, 0.4f }, false);
        }
        for (float wz : { z - 70.0f, z - 20.0f, z + 35.0f })
        {
            AddBatchedBox(buckets, StaticMatBucket::Brick,      { x + 32.0f, 7.5f, wz }, { 24.0f, 15.0f, 34.0f }, true);
            AddBatchedBox(buckets, StaticMatBucket::Concrete,   { x + 32.0f, 15.4f, wz }, { 25.0f, 0.8f, 35.0f }, false);
            AddBatchedBox(buckets, StaticMatBucket::RedAccent,  { x + 19.8f, 4.2f, wz }, { 0.5f, 1.2f, 18.0f }, false);
        }
    }

    // 5. PAYCOM CENTER (BATTLE ARENA at -45, 45)
    {
        float x = gp.arenaCenter.x, z = gp.arenaCenter.z;
        float r = gp.arenaRadius;
        AddBatchedBox(buckets, StaticMatBucket::Concrete,   { x, 0.08f, z }, { r * 2.25f, 0.16f, r * 2.25f }, false);
        AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { x, 0.16f, z }, { r * 1.75f, 0.14f, r * 1.75f }, false);
        const int segs = 16;
        for (int s = 0; s < segs; ++s)
        {
            if (s == 0 || s == 4 || s == 8 || s == 12) continue;
            float a = (static_cast<float>(s) / segs) * 6.28318f;
            float wx = x + std::cos(a) * (r + 3.0f);
            float wz = z + std::sin(a) * (r + 3.0f);
            AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { wx, 8.5f, wz }, { 11.5f, 17.0f, 11.5f }, true);
            AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { wx, 17.5f, wz }, { 12.2f, 1.2f, 12.2f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampGlow,   { wx, 13.0f, wz }, { 12.0f, 0.8f, 12.0f }, false);
        }
    }

    // 6. AUTOMOBILE ALLEY (10, -410)
    for (int i = -2; i <= 2; ++i)
    {
        float sx = gp.autoAlleyPos.x + i * 26.0f;
        float sz = gp.autoAlleyPos.z - 22.0f;
        AddBatchedBox(buckets, StaticMatBucket::Brick,      { sx, 6.0f, sz }, { 20.0f, 12.0f, 16.0f }, true);
        AddBatchedBox(buckets, StaticMatBucket::Glass,      { sx, 2.5f, sz + 8.1f }, { 15.0f, 4.2f, 0.25f }, false);
        AddBatchedBox(buckets, StaticMatBucket::RedAccent,  { sx, 6.8f, sz + 8.4f }, { 12.0f, 1.4f, 0.45f }, false);
    }

    // 7. SOUTH OKC — WD DISTRIBUTING (807 SE 83RD ST at 40, 375)
    {
        float x = gp.wdShopPos.x, z = gp.wdShopPos.z;
        AddBatchedBox(buckets, StaticMatBucket::Concrete,   { x, 0.06f, z }, { 64.0f, 0.12f, 56.0f }, false);
        for (float px = -18.0f; px <= 18.0f; px += 4.5f)
            AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { x + px, 0.13f, z - 19.0f }, { 0.22f, 0.02f, 5.2f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Concrete,   { x, 5.2f, z + 6.0f }, { 38.0f, 10.4f, 22.0f }, true);
        AddBatchedBox(buckets, StaticMatBucket::Brick,      { x, 1.8f, z - 5.15f }, { 38.2f, 3.6f, 0.35f }, false);
        AddBatchedBox(buckets, StaticMatBucket::RedAccent,  { x, 10.2f, z - 5.2f }, { 38.6f, 0.9f, 0.5f }, false);
        for (float bx : { -11.0f, 0.0f, 11.0f })
        {
            AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { x + bx, 2.7f, z - 5.25f }, { 6.2f, 5.2f, 0.25f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampGlow,   { x + bx, 5.9f, z - 5.35f }, { 1.4f, 0.35f, 0.35f }, false);
        }
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { x, 12.2f, z - 4.8f }, { 20.0f, 2.4f, 0.6f }, false);
        AddBatchedBox(buckets, StaticMatBucket::RedAccent,  { x - 24.0f, 2.2f, z - 22.0f }, { 5.8f, 3.2f, 0.7f }, true);
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { x - 24.0f, 3.9f, z - 22.0f }, { 6.2f, 0.5f, 0.85f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Bark,       { x + 23.0f, 1.1f, z + 6.0f }, { 3.2f, 2.2f, 3.2f }, true);
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { x + 23.0f, 1.3f, z + 11.5f }, { 3.8f, 2.6f, 2.8f }, true);
    }

    // 8. 4 OKC Shops & 2 Quest Boards
    for (const auto& sh : gp.shops)
    {
        float x = sh.worldPos.x, z = sh.worldPos.z;
        AddBatchedBox(buckets, StaticMatBucket::Brick,      { x, 3.5f, z - 6.0f }, { 11.0f, 7.0f, 8.0f }, true);
        AddBatchedBox(buckets, StaticMatBucket::Concrete,   { x, 7.25f, z - 6.0f }, { 11.6f, 0.5f, 8.6f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Glass,      { x, 2.1f, z - 1.92f }, { 7.8f, 3.2f, 0.16f }, false);
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { x, 4.9f, z - 1.80f }, { 8.8f, 0.9f, 0.35f }, false);
    }
    for (int i = 0; i < 2; ++i)
    {
        XMFLOAT3 qp = gp.questBoardPos[i];
        AddBatchedBox(buckets, StaticMatBucket::Bark,       { qp.x, 1.5f, qp.z }, { 2.4f, 2.2f, 0.35f }, true);
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { qp.x, 2.7f, qp.z }, { 2.6f, 0.35f, 0.45f }, false);
    }

    // 9. REAL OKC BUILDINGS FROM assets/data/okc_layout.json (91 real buildings!)
    {
        std::string layoutRaw;
        mjson::Value layoutRoot;
        if (AssetResolver::ReadTextFile(resolver.Resolve("data/okc_layout.json"), layoutRaw) && mjson::Parse(layoutRaw, layoutRoot))
        {
            const auto& bArr = layoutRoot.Get("buildings");
            if (bArr.IsArray())
            {
                for (const auto& bv : bArr.aVal)
                {
                    float bx = bv.Get("x").AsFloat(0.0f);
                    float bz = bv.Get("z").AsFloat(0.0f);
                    float bw = std::clamp(bv.Get("w").AsFloat(16.0f), 8.0f, 64.0f);
                    float bd = std::clamp(bv.Get("d").AsFloat(16.0f), 8.0f, 64.0f);
                    float bh = std::clamp(bv.Get("h").AsFloat(14.0f), 7.0f, 120.0f);
                    if (physics::Dist2D({ bx, 0, bz }, gp.arenaCenter) < gp.arenaRadius + 16.0f) continue;
                    if (physics::Dist2D({ bx, 0, bz }, gp.wdShopPos) < 38.0f) continue;
                    if (physics::Dist2D({ bx, 0, bz }, gp.devonTowerPos) < 32.0f) continue;
                    if (physics::Dist2D({ bx, 0, bz }, { 0.0f, 0.0f, -136.0f }) < 24.0f) continue;

                    std::string matStr = bv.Get("mat").AsString("concrete");
                    StaticMatBucket bMat = (matStr == "brick") ? StaticMatBucket::Brick :
                                           (matStr == "glass" ? StaticMatBucket::Glass : StaticMatBucket::Concrete);
                    AddBatchedBox(buckets, bMat, { bx, bh * 0.5f, bz }, { bw, bh, bd }, true);
                    AddBatchedBox(buckets, StaticMatBucket::Concrete, { bx, bh + 0.45f, bz }, { bw + 0.8f, 0.9f, bd + 0.8f }, false);
                    if (bh >= 18.0f)
                        AddBatchedBox(buckets, StaticMatBucket::Glass, { bx, bh * 0.52f, bz }, { bw + 0.28f, bh * 0.68f, bd * 0.72f }, false);
                    if (bh >= 12.0f)
                        AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { bx, bh + 1.8f, bz }, { bw * 0.35f, 2.2f, bd * 0.35f }, false);
                    if (matStr == "brick")
                        AddBatchedBox(buckets, StaticMatBucket::RedAccent, { bx, 3.6f, bz + bd * 0.5f + 0.45f }, { bw * 0.65f, 0.35f, 1.1f }, false);
                }
            }
        }
    }

    // Streetlights along OKC boulevards (turn on at dusk/night)
    for (float p = -360.0f; p <= 360.0f; p += 60.0f)
    {
        for (float av : { -120.0f, 0.0f, 120.0f })
        {
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { p, 3.2f, av + 10.0f }, { 0.25f, 6.4f, 0.25f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampGlow, { p, 6.5f, av + 10.0f }, { 0.85f, 0.4f, 0.85f }, false);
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
    m_playerRide = m_playerModel.FindAnimation("ride");

    m_carModel.Load(device, ctx, resolver.Resolve("models/car_concept.glb"));
    m_eggModel.Load(device, ctx, resolver.Resolve("models/dino_egg.glb"));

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
    std::vector<XMFLOAT2> innerLoop    = { { -28, 28 }, { 28, 28 }, { 28, -28 }, { -28, -28 } };
    std::vector<XMFLOAT2> innerLoopRev = { { -31, -31 }, { 31, -31 }, { 31, 31 }, { -31, 31 } };
    std::vector<XMFLOAT2> midLoop      = { { -112, 112 }, { 112, 112 }, { 112, -112 }, { -112, -112 } };
    std::vector<XMFLOAT2> midLoopRev   = { { -116, -116 }, { 116, -116 }, { 116, 116 }, { -116, 116 } };
    std::vector<XMFLOAT2> outerLoop    = { { -216, -216 }, { 216, -216 }, { 216, 216 }, { -216, 216 } };
    XMFLOAT4 carTints[8] = {
        { 1.0f, 1.0f, 1.0f, 1.0f }, { 0.72f, 0.85f, 1.05f, 1.0f },
        { 0.85f, 0.96f, 0.82f, 1.0f }, { 1.05f, 0.92f, 0.72f, 1.0f },
        { 0.96f, 0.74f, 0.74f, 1.0f }, { 0.84f, 0.84f, 0.98f, 1.0f },
        { 0.95f, 0.88f, 0.62f, 1.0f }, { 0.76f, 0.94f, 0.92f, 1.0f }
    };
    int carCount = std::clamp(gp.cfg.trafficCount, 0, 20);
    for (int i = 0; i < carCount; ++i)
    {
        TrafficCar c;
        int loopId = i % 5;
        if (loopId == 0) c.waypoints = innerLoop;
        else if (loopId == 1) c.waypoints = innerLoopRev;
        else if (loopId == 2) c.waypoints = midLoop;
        else if (loopId == 3) c.waypoints = midLoopRev;
        else c.waypoints = outerLoop;
        c.nextWp = static_cast<size_t>((i / 2) % 4);
        size_t prevWp = (c.nextWp + 3) % 4;
        float t = static_cast<float>((i * 37) % 100) / 100.0f;
        float sx = c.waypoints[prevWp].x + (c.waypoints[c.nextWp].x - c.waypoints[prevWp].x) * t;
        float sz = c.waypoints[prevWp].y + (c.waypoints[c.nextWp].y - c.waypoints[prevWp].y) * t;
        c.pos = { sx, 0.16f, sz };
        c.maxSpeed = 14.0f + (i % 5) * 0.65f;
        c.currentSpeed = c.maxSpeed * 0.6f;
        c.tint = carTints[i % 8];
        m_cars.push_back(std::move(c));
    }

    // ================================================================
    // SIDEWALK PEDESTRIANS (64+ lively citizens across Central Park,
    // Downtown, Midtown, and outer neighborhood sidewalks!)
    // ================================================================
    m_peds.clear();
    std::vector<std::vector<XMFLOAT2>> pedLoops = {
        { { -20, 20 }, { 20, 20 }, { 20, -20 }, { -20, -20 } },          // Central Park perimeter
        { { -17, -17 }, { 17, -17 }, { 17, 17 }, { -17, 17 } },          // Inner Park promenade
        { { -104, 104 }, { 104, 104 }, { 104, 34 }, { -104, 34 } },      // North Downtown sidewalks
        { { -104, -34 }, { 104, -34 }, { 104, -104 }, { -104, -104 } },  // South Midtown sidewalks
        { { 34, 104 }, { 104, 104 }, { 104, -104 }, { 34, -104 } },      // East Avenue sidewalks
        { { -104, 104 }, { -34, 104 }, { -34, -104 }, { -104, -104 } },  // West Avenue sidewalks
        { { 116, 164 }, { 164, 164 }, { 164, 116 }, { 116, 116 } },      // NE Botanical Park walk
        { { -164, 164 }, { -116, 164 }, { -116, 116 }, { -164, 116 } },  // NW Dino Meadow walk
        { { 116, -116 }, { 164, -116 }, { 164, -164 }, { 116, -164 } },  // SE Riverside Park walk
        { { -204, 44 }, { -156, 44 }, { -156, -4 }, { -204, -4 } }       // Westside Commons walk
    };
    XMFLOAT4 pedTints[10] = {
        { 0.96f, 0.86f, 0.78f, 1.0f }, { 0.78f, 0.88f, 1.08f, 1.0f },
        { 0.84f, 1.04f, 0.82f, 1.0f }, { 1.08f, 0.78f, 0.82f, 1.0f },
        { 1.05f, 0.96f, 0.72f, 1.0f }, { 0.88f, 0.78f, 1.06f, 1.0f },
        { 0.74f, 0.96f, 0.96f, 1.0f }, { 1.08f, 0.84f, 0.68f, 1.0f },
        { 0.82f, 0.82f, 0.88f, 1.0f }, { 0.98f, 0.76f, 0.94f, 1.0f }
    };
    int pedCount = std::clamp(gp.cfg.pedestrianCount, 0, 100);
    for (int i = 0; i < pedCount; ++i)
    {
        SidewalkPedestrian ped;
        // Weight first 20 pedestrians around Central Park & inner shops so spawn feels lively right away!
        size_t li = (i < 20) ? static_cast<size_t>(i % 2) : static_cast<size_t>(i % pedLoops.size());
        ped.waypoints = pedLoops[li];
        ped.nextWp = static_cast<size_t>(i % ped.waypoints.size());
        size_t prevWp = (ped.nextWp + ped.waypoints.size() - 1) % ped.waypoints.size();
        float t = static_cast<float>((i * 53 + 17) % 100) / 100.0f;
        float sx = ped.waypoints[prevWp].x + (ped.waypoints[ped.nextWp].x - ped.waypoints[prevWp].x) * t;
        float sz = ped.waypoints[prevWp].y + (ped.waypoints[ped.nextWp].y - ped.waypoints[prevWp].y) * t;
        ped.pos = { sx, 0.14f, sz };
        ped.speed = 1.65f + static_cast<float>(i % 5) * 0.25f;
        ped.animTime = static_cast<float>(i) * 0.6f;
        ped.tint = pedTints[i % 10];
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


static HumanAppearance MakePlayerAppearance(const PlayerState& p)
{
    static const XMFLOAT4 kSkins[6] = {
        { 0.96f, 0.82f, 0.72f, 1.0f }, // Light
        { 0.92f, 0.74f, 0.60f, 1.0f }, // Fair
        { 0.84f, 0.64f, 0.48f, 1.0f }, // Tan
        { 0.76f, 0.57f, 0.41f, 1.0f }, // Olive
        { 0.58f, 0.39f, 0.27f, 1.0f }, // Brown
        { 0.38f, 0.24f, 0.16f, 1.0f }, // Deep
    };
    static const XMFLOAT4 kHairs[7] = {
        { 0.24f, 0.15f, 0.09f, 1.0f }, // Brown
        { 0.09f, 0.09f, 0.10f, 1.0f }, // Black
        { 0.85f, 0.72f, 0.38f, 1.0f }, // Blonde
        { 0.68f, 0.22f, 0.11f, 1.0f }, // Red
        { 0.92f, 0.36f, 0.66f, 1.0f }, // Pink
        { 0.20f, 0.52f, 0.92f, 1.0f }, // Blue
        { 0.78f, 0.80f, 0.84f, 1.0f }, // Silver
    };
    static const XMFLOAT4 kJackets[10] = {
        { 0.78f, 0.18f, 0.18f, 1.0f }, // Red
        { 0.18f, 0.42f, 0.82f, 1.0f }, // Blue
        { 0.18f, 0.58f, 0.32f, 1.0f }, // Green
        { 0.14f, 0.15f, 0.18f, 1.0f }, // Black
        { 0.88f, 0.88f, 0.90f, 1.0f }, // White
        { 0.88f, 0.68f, 0.16f, 1.0f }, // Gold
        { 0.52f, 0.22f, 0.76f, 1.0f }, // Purple
        { 0.92f, 0.44f, 0.12f, 1.0f }, // Orange
        { 0.14f, 0.64f, 0.66f, 1.0f }, // Teal
        { 0.58f, 0.10f, 0.22f, 1.0f }, // Crimson
    };
    static const XMFLOAT4 kPants[8] = {
        { 0.22f, 0.34f, 0.54f, 1.0f }, // Denim
        { 0.13f, 0.14f, 0.16f, 1.0f }, // Black
        { 0.72f, 0.64f, 0.48f, 1.0f }, // Khaki
        { 0.42f, 0.44f, 0.48f, 1.0f }, // Gray
        { 0.32f, 0.38f, 0.24f, 1.0f }, // Olive
        { 0.58f, 0.18f, 0.18f, 1.0f }, // Red
        { 0.14f, 0.20f, 0.36f, 1.0f }, // Navy
        { 0.64f, 0.52f, 0.36f, 1.0f }, // Tan
    };
    HumanAppearance a;
    a.skin   = kSkins[std::clamp(p.skinIdx, 0, 5)];
    a.hair   = kHairs[std::clamp(p.hairIdx, 0, 6)];
    a.jacket = kJackets[std::clamp(p.jacketIdx, 0, 9)];
    a.pants  = kPants[std::clamp(p.pantsIdx, 0, 7)];
    a.shoes  = { 0.88f, 0.88f, 0.90f, 1.0f };
    return a;
}

static HumanAppearance MakePedAppearance(size_t idx, const XMFLOAT4& jacketTint)
{
    static const XMFLOAT4 kSkins[6] = {
        { 0.95f, 0.81f, 0.70f, 1.0f }, { 0.88f, 0.70f, 0.56f, 1.0f }, { 0.80f, 0.60f, 0.45f, 1.0f },
        { 0.70f, 0.50f, 0.36f, 1.0f }, { 0.54f, 0.36f, 0.24f, 1.0f }, { 0.36f, 0.22f, 0.15f, 1.0f },
    };
    static const XMFLOAT4 kHairs[5] = {
        { 0.20f, 0.13f, 0.08f, 1.0f }, { 0.09f, 0.09f, 0.10f, 1.0f }, { 0.78f, 0.65f, 0.34f, 1.0f },
        { 0.55f, 0.20f, 0.12f, 1.0f }, { 0.52f, 0.53f, 0.56f, 1.0f },
    };
    static const XMFLOAT4 kPants[4] = {
        { 0.22f, 0.34f, 0.54f, 1.0f }, { 0.15f, 0.16f, 0.19f, 1.0f },
        { 0.68f, 0.60f, 0.45f, 1.0f }, { 0.36f, 0.38f, 0.42f, 1.0f },
    };
    HumanAppearance a;
    a.skin   = kSkins[idx % 6];
    a.hair   = kHairs[(idx * 3 + 1) % 5];
    a.jacket = { std::clamp(jacketTint.x * 0.78f, 0.12f, 0.92f),
                 std::clamp(jacketTint.y * 0.78f, 0.12f, 0.92f),
                 std::clamp(jacketTint.z * 0.78f, 0.12f, 0.92f), 1.0f };
    a.pants  = kPants[(idx * 2 + 1) % 4];
    a.shoes  = { 0.85f, 0.85f, 0.88f, 1.0f };
    return a;
}

void CityWorld::DrawHeldWeapon(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    ID3D11ShaderResourceView* fallbackWhite,
    const XMMATRIX& handWorld,
    ToolSlot tool,
    bool shadowPass) const
{
    PbrMaterial woodMat;  woodMat.baseColorFactor  = { 0.46f, 0.28f, 0.14f, 1.0f }; woodMat.roughnessFactor = 0.78f;
    PbrMaterial metalMat; metalMat.baseColorFactor = { 0.24f, 0.26f, 0.29f, 1.0f }; metalMat.metallicFactor = 0.82f; metalMat.roughnessFactor = 0.30f;
    PbrMaterial steelMat; steelMat.baseColorFactor = { 0.72f, 0.75f, 0.80f, 1.0f }; steelMat.metallicFactor = 0.90f; steelMat.roughnessFactor = 0.22f;
    PbrMaterial oliveMat; oliveMat.baseColorFactor = { 0.25f, 0.34f, 0.20f, 1.0f }; oliveMat.roughnessFactor = 0.65f;
    PbrMaterial ropeMat;  ropeMat.baseColorFactor  = { 0.80f, 0.66f, 0.42f, 1.0f }; ropeMat.roughnessFactor = 0.85f;

    switch (tool)
    {
    case ToolSlot::Axe:
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.06f, 0.72f, 0.06f) * XMMatrixTranslation(0, 0.24f, 0.06f) * handWorld, woodMat, shadowPass);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.05f, 0.22f, 0.24f) * XMMatrixTranslation(0, 0.56f, 0.12f) * handWorld, steelMat, shadowPass);
        break;
    case ToolSlot::Pickaxe:
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.06f, 0.76f, 0.06f) * XMMatrixTranslation(0, 0.25f, 0.06f) * handWorld, woodMat, shadowPass);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.07f, 0.09f, 0.52f) * XMMatrixTranslation(0, 0.60f, 0.06f) * handWorld, steelMat, shadowPass);
        break;
    case ToolSlot::TamingRope:
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.24f, 0.08f, 0.24f) * XMMatrixTranslation(0, 0.08f, 0.18f) * handWorld, ropeMat, shadowPass);
        break;
    case ToolSlot::TranqBow:
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.06f, 0.95f, 0.14f) * XMMatrixTranslation(0, 0.15f, 0.16f) * handWorld, woodMat, shadowPass);
        break;
    case ToolSlot::Sword:
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.05f, 0.20f, 0.05f) * XMMatrixTranslation(0, 0.06f, 0.04f) * handWorld, woodMat, shadowPass);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.22f, 0.05f, 0.06f) * XMMatrixTranslation(0, 0.18f, 0.04f) * handWorld, metalMat, shadowPass);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.04f, 0.88f, 0.09f) * XMMatrixTranslation(0, 0.64f, 0.04f) * handWorld, steelMat, shadowPass);
        break;
    case ToolSlot::Pistol:
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.06f, 0.16f, 0.09f) * XMMatrixTranslation(0, 0.04f, 0.04f) * handWorld, metalMat, shadowPass);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.06f, 0.08f, 0.28f) * XMMatrixTranslation(0, 0.12f, 0.14f) * handWorld, metalMat, shadowPass);
        break;
    case ToolSlot::Shotgun:
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.08f, 0.11f, 0.42f) * XMMatrixTranslation(0, 0.08f, 0.02f) * handWorld, woodMat, shadowPass);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.07f, 0.08f, 0.68f) * XMMatrixTranslation(0, 0.12f, 0.36f) * handWorld, metalMat, shadowPass);
        break;
    case ToolSlot::AssaultRifle:
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.08f, 0.13f, 0.78f) * XMMatrixTranslation(0, 0.10f, 0.26f) * handWorld, metalMat, shadowPass);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.05f, 0.22f, 0.09f) * XMMatrixTranslation(0, -0.02f, 0.28f) * handWorld, metalMat, shadowPass);
        break;
    case ToolSlot::SniperRifle:
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.07f, 0.11f, 1.18f) * XMMatrixTranslation(0, 0.10f, 0.42f) * handWorld, metalMat, shadowPass);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.06f, 0.07f, 0.32f) * XMMatrixTranslation(0, 0.19f, 0.24f) * handWorld, steelMat, shadowPass);
        break;
    case ToolSlot::RocketLauncher:
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.18f, 0.18f, 1.32f) * XMMatrixTranslation(0.06f, 0.16f, 0.28f) * handWorld, oliveMat, shadowPass);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.22f, 0.22f, 0.18f) * XMMatrixTranslation(0.06f, 0.16f, 0.94f) * handWorld, metalMat, shadowPass);
        break;
    default:
        break;
    }
}

void CityWorld::DrawDetailedVehicle(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    ID3D11ShaderResourceView* fallbackWhite,
    const XMFLOAT3& pos,
    float yaw,
    float wheelSpin,
    const XMFLOAT4& bodyColor,
    bool isPolice,
    float sirenPhase,
    bool shadowPass) const
{
    XMMATRIX base = XMMatrixRotationY(yaw) * XMMatrixTranslation(pos.x, pos.y, pos.z);
    PbrMaterial bodyMat; bodyMat.baseColorFactor = isPolice ? XMFLOAT4{ 0.10f, 0.12f, 0.16f, 1.0f } : bodyColor; bodyMat.metallicFactor = 0.55f; bodyMat.roughnessFactor = 0.28f;
    PbrMaterial whiteMat; whiteMat.baseColorFactor = { 0.94f, 0.95f, 0.97f, 1.0f }; whiteMat.metallicFactor = 0.35f; whiteMat.roughnessFactor = 0.30f;
    PbrMaterial glassMat; glassMat.baseColorFactor = { 0.14f, 0.22f, 0.30f, 1.0f }; glassMat.metallicFactor = 0.2f; glassMat.roughnessFactor = 0.10f;
    PbrMaterial tireMat;  tireMat.baseColorFactor  = { 0.10f, 0.10f, 0.11f, 1.0f }; tireMat.roughnessFactor = 0.88f;
    PbrMaterial rimMat;   rimMat.baseColorFactor   = { 0.78f, 0.80f, 0.84f, 1.0f }; rimMat.metallicFactor = 0.85f; rimMat.roughnessFactor = 0.25f;
    PbrMaterial headMat;  headMat.baseColorFactor  = { 1.0f, 0.96f, 0.80f, 1.0f }; headMat.emissiveBoost = 2.2f;
    PbrMaterial tailMat;  tailMat.baseColorFactor  = { 0.96f, 0.12f, 0.10f, 1.0f }; tailMat.emissiveBoost = 1.8f;

    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.92f, 0.62f, 4.45f) * XMMatrixTranslation(0, 0.62f, 0) * base, bodyMat, shadowPass);
    if (isPolice)
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.96f, 0.56f, 1.85f) * XMMatrixTranslation(0, 0.64f, -0.05f) * base, whiteMat, shadowPass);
    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.66f, 0.58f, 2.10f) * XMMatrixTranslation(0, 1.18f, -0.18f) * base, isPolice ? whiteMat : bodyMat, shadowPass);
    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.58f, 0.44f, 2.16f) * XMMatrixTranslation(0, 1.17f, -0.18f) * base, glassMat, shadowPass);
    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.88f, 0.22f, 0.10f) * XMMatrixTranslation(0, 0.58f, 2.24f) * base, tireMat, shadowPass);
    for (float sx : { -0.68f, 0.68f })
    {
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.36f, 0.16f, 0.08f) * XMMatrixTranslation(sx, 0.66f, 2.24f) * base, headMat, shadowPass);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.38f, 0.16f, 0.08f) * XMMatrixTranslation(sx, 0.68f, -2.24f) * base, tailMat, shadowPass);
    }
    for (float wx : { -0.96f, 0.96f })
    {
        for (float wz : { -1.35f, 1.35f })
        {
            XMMATRIX wm = XMMatrixRotationX(wheelSpin) * XMMatrixTranslation(wx, 0.36f, wz) * base;
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.28f, 0.68f, 0.68f) * wm, tireMat, shadowPass);
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.31f, 0.34f, 0.34f) * wm, rimMat, shadowPass);
        }
    }
    if (isPolice && !shadowPass)
    {
        bool flashA = (std::sin(sirenPhase) >= 0.0f);
        PbrMaterial redL;  redL.baseColorFactor  = { 1.0f, 0.08f, 0.08f, 1.0f }; redL.emissiveBoost  = 4.5f;
        PbrMaterial blueL; blueL.baseColorFactor = { 0.10f, 0.42f, 1.0f, 1.0f }; blueL.emissiveBoost = 4.5f;
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.56f, 0.16f, 0.28f) * XMMatrixTranslation(-0.34f, 1.54f, -0.15f) * base, flashA ? redL : blueL, false);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.56f, 0.16f, 0.28f) * XMMatrixTranslation( 0.34f, 1.54f, -0.15f) * base, flashA ? blueL : redL, false);
    }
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

        // Hidden Realistic Speckled Dinosaur Egg Nests (dino_egg.glb in twig nest ring!)
        for (const auto& eg : gp.eggs)
        {
            if (eg.collected) continue;
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.25f, 0.16f, 1.25f) * XMMatrixTranslation(eg.pos.x, 0.08f, eg.pos.z), m_materials[static_cast<int>(StaticMatBucket::Bark)], shadowPass);
            if (m_eggModel.IsLoaded())
            {
                XMMATRIX ew = XMMatrixScaling(0.95f, 0.95f, 0.95f) * XMMatrixTranslation(eg.pos.x, 0.12f, eg.pos.z);
                m_eggModel.Draw(ctx, objectCB, boneCB, ew, fallbackWhite, shadowPass, false, { 1, 1, 1, 1 });
            }
            else
            {
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.55f, 0.78f, 0.55f) * XMMatrixTranslation(eg.pos.x, 0.45f, eg.pos.z), m_materials[static_cast<int>(StaticMatBucket::ArenaStone)], shadowPass);
            }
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

    // 3. Detailed Multi-Part Street Traffic Cars
    if (!transparentPass)
    {
        for (const auto& car : m_cars)
            DrawDetailedVehicle(ctx, objectCB, fallbackWhite, car.pos, car.yaw, car.currentSpeed * 0.45f, car.tint, false, 0.0f, shadowPass);
    }

    // 4. GTA 5 Interactive Pedestrians (walk, flee, fight-back, KO pose!)
    if (m_playerModel.IsLoaded())
    {
        for (size_t pedIdx = 0; pedIdx < gp.pedestrians.size(); ++pedIdx)
        {
            const auto& ped = gp.pedestrians[pedIdx];
            bool nearAny = false;
            for (int pi = 0; pi < activePlayers; ++pi)
                if (physics::Dist2D(ped.pos, gp.players[pi].pos) < (shadowPass ? 75.0f : 125.0f)) { nearAny = true; break; }
            if (!nearAny) continue;
            int pAnim = (ped.state == PedState::Flee || ped.state == PedState::Fight) ? (m_playerRun >= 0 ? m_playerRun : m_playerWalk) : (m_playerWalk >= 0 ? m_playerWalk : 0);
            m_playerModel.UpdateAnimation(pAnim >= 0 ? pAnim : 0, ped.animTime);
            XMMATRIX ko = (ped.state == PedState::KnockedOut) ? (XMMatrixRotationX(1.52f) * XMMatrixTranslation(0, 0.25f, 0)) : XMMatrixIdentity();
            XMMATRIX w = ko * XMMatrixRotationY(ped.yaw + 3.14159f) * XMMatrixTranslation(ped.pos.x, ped.pos.y, ped.pos.z);
            HumanAppearance pa = MakePedAppearance(pedIdx, { 1, 1, 1, 1 });
            XMFLOAT4 pTint = (ped.hitFlashTimer > 0.0f) ? XMFLOAT4{ 1.4f, 0.65f, 0.65f, 1.0f } : XMFLOAT4{ 1, 1, 1, 1 };
            m_playerModel.Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, pTint, &pa);
        }
    }

    // 4a. Flying Building Debris Chunks & Building Damage Sites + Construction Repair Crews
    if (!transparentPass)
    {
        for (const auto& ch : gp.debris)
        {
            const auto& mat = m_materials[static_cast<int>(ch.isBrick ? StaticMatBucket::Brick : StaticMatBucket::Concrete)];
            XMMATRIX w = XMMatrixScaling(ch.size, ch.size * 0.75f, ch.size) * XMMatrixRotationY(ch.rot) * XMMatrixTranslation(ch.pos.x, ch.pos.y, ch.pos.z);
            DrawUnitBox(ctx, objectCB, fallbackWhite, w, mat, shadowPass);
        }

        PbrMaterial crackMat;
        crackMat.baseColorFactor = { 0.16f, 0.14f, 0.13f, 1.0f };
        crackMat.roughnessFactor = 0.96f;

        PbrMaterial coneMat;
        coneMat.baseColorFactor = { 0.98f, 0.42f, 0.06f, 1.0f };
        coneMat.roughnessFactor = 0.55f;

        PbrMaterial hatMat;
        hatMat.baseColorFactor = { 0.98f, 0.84f, 0.10f, 1.0f };
        hatMat.roughnessFactor = 0.35f;

        for (const auto& ds : gp.damageSites)
        {
            if (ds.damage <= 0.01f) continue;
            float dmgScale = std::clamp(ds.damage, 0.15f, 1.0f);
            float yaw = std::atan2(ds.normal.x, ds.normal.z);

            // Cracked/smashed wall damage mark + rubble pile at base
            XMMATRIX scarW = XMMatrixScaling(3.2f * dmgScale, 2.8f * dmgScale, 0.38f)
                * XMMatrixRotationY(yaw)
                * XMMatrixTranslation(ds.pos.x + ds.normal.x * 0.12f, 1.6f * dmgScale, ds.pos.z + ds.normal.z * 0.12f);
            DrawUnitBox(ctx, objectCB, fallbackWhite, scarW, crackMat, shadowPass);

            const auto& rubMat = m_materials[static_cast<int>(ds.isBrick ? StaticMatBucket::Brick : StaticMatBucket::Concrete)];
            XMMATRIX rubW = XMMatrixScaling(2.6f * dmgScale, 0.55f * dmgScale, 1.3f * dmgScale)
                * XMMatrixRotationY(yaw)
                * XMMatrixTranslation(ds.pos.x + ds.normal.x * 0.9f, 0.25f * dmgScale, ds.pos.z + ds.normal.z * 0.9f);
            DrawUnitBox(ctx, objectCB, fallbackWhite, rubW, rubMat, shadowPass);

            // Dispatched Construction Repair Crew (orange safety cones, barrier, 3 hi-vis workers)
            if (ds.crewDispatched)
            {
                float tx = -ds.normal.z;
                float tz = ds.normal.x;
                // 4 orange safety cones + striped barrier rail around the work zone
                for (int ci = -1; ci <= 1; ci += 2)
                {
                    float cx = ds.pos.x + ds.normal.x * 3.8f + tx * (ci * 2.4f);
                    float cz = ds.pos.z + ds.normal.z * 3.8f + tz * (ci * 2.4f);
                    DrawUnitBox(ctx, objectCB, fallbackWhite,
                        XMMatrixScaling(0.45f, 0.85f, 0.45f) * XMMatrixTranslation(cx, 0.42f, cz), coneMat, shadowPass);
                }
                DrawUnitBox(ctx, objectCB, fallbackWhite,
                    XMMatrixScaling(3.8f, 0.32f, 0.18f) * XMMatrixRotationY(yaw)
                    * XMMatrixTranslation(ds.pos.x + ds.normal.x * 4.2f, 0.85f, ds.pos.z + ds.normal.z * 4.2f),
                    coneMat, shadowPass);

                // 3 construction workers in hi-vis orange vests + yellow hard hats
                for (int wi = 0; wi < 3; ++wi)
                {
                    const auto& wk = ds.workers[wi];
                    if (m_playerModel.IsLoaded())
                    {
                        m_playerModel.UpdateAnimation(m_playerWalk >= 0 ? m_playerWalk : 0, wk.animTime);
                        XMMATRIX ww = XMMatrixRotationY(wk.yaw + 3.14159f) * XMMatrixTranslation(wk.pos.x, wk.pos.y, wk.pos.z);
                        HumanAppearance wa = MakePedAppearance(static_cast<size_t>(wi) + 7, { 1, 1, 1, 1 });
                        wa.jacket = { 0.96f, 0.46f, 0.08f, 1.0f }; // Hi-vis orange vest
                        wa.pants  = { 0.24f, 0.34f, 0.48f, 1.0f }; // Work jeans
                        wa.shoes  = { 0.38f, 0.24f, 0.14f, 1.0f }; // Work boots
                        m_playerModel.Draw(ctx, objectCB, boneCB, ww, fallbackWhite, shadowPass, transparentPass, { 1, 1, 1, 1 }, &wa);
                    }
                    // Yellow hard hat
                    DrawUnitBox(ctx, objectCB, fallbackWhite,
                        XMMatrixScaling(0.42f, 0.24f, 0.42f) * XMMatrixTranslation(wk.pos.x, wk.pos.y + 1.88f, wk.pos.z),
                        hatMat, shadowPass);
                }
            }
        }
    }

    // 4a2. Police Officers & Patrol Cruisers with Alternating Flashing Red/Blue Lightbars!
    if (!gp.policeUnits.empty())
    {
        PbrMaterial redLight, blueLight, capMat;
        redLight.baseColorFactor  = { 1.0f, 0.12f, 0.10f, 1.0f }; redLight.emissiveBoost  = 4.5f;
        blueLight.baseColorFactor = { 0.12f, 0.42f, 1.0f, 1.0f }; blueLight.emissiveBoost = 4.5f;
        capMat.baseColorFactor    = { 0.08f, 0.14f, 0.34f, 1.0f }; capMat.roughnessFactor = 0.6f;

        for (const auto& pu : gp.policeUnits)
        {
            bool flashA = (std::sin(pu.sirenPhase) >= 0.0f);
            if (pu.isCruiser)
            {
                if (!transparentPass)
                    DrawDetailedVehicle(ctx, objectCB, fallbackWhite, { pu.pos.x, 0.0f, pu.pos.z }, pu.yaw, pu.animTime * 4.0f, { 0.10f, 0.12f, 0.16f, 1.0f }, true, pu.sirenPhase, shadowPass);
            }
            else
            {
                if (m_playerModel.IsLoaded())
                {
                    m_playerModel.UpdateAnimation(m_playerRun >= 0 ? m_playerRun : (m_playerWalk >= 0 ? m_playerWalk : 0), pu.animTime);
                    XMMATRIX ow = XMMatrixRotationY(pu.yaw + 3.14159f) * XMMatrixTranslation(pu.pos.x, pu.pos.y, pu.pos.z);
                    HumanAppearance oa = MakePedAppearance(static_cast<size_t>(&pu - gp.policeUnits.data()) + 2, { 1, 1, 1, 1 });
                    oa.jacket = { 0.12f, 0.20f, 0.44f, 1.0f }; // Dark navy police uniform
                    oa.pants  = { 0.10f, 0.15f, 0.32f, 1.0f };
                    oa.shoes  = { 0.08f, 0.08f, 0.10f, 1.0f };
                    m_playerModel.Draw(ctx, objectCB, boneCB, ow, fallbackWhite, shadowPass, transparentPass, { 1, 1, 1, 1 }, &oa);
                }
                if (!transparentPass)
                {
                    DrawUnitBox(ctx, objectCB, fallbackWhite,
                        XMMatrixScaling(0.42f, 0.20f, 0.46f) * XMMatrixRotationY(pu.yaw)
                        * XMMatrixTranslation(pu.pos.x, pu.pos.y + 1.88f, pu.pos.z), capMat, shadowPass);
                }
            }
        }
    }

    // 4a2b. Visceral Combat Blood Particles & Persistent Ground Splatter Decals
    if (!transparentPass && gp.userGoreEffects && (!gp.bloodParticles.empty() || !gp.bloodDecals.empty()))
    {
        PbrMaterial bloodMat;
        bloodMat.baseColorFactor = { 0.62f, 0.03f, 0.04f, 1.0f };
        bloodMat.roughnessFactor = 0.25f;
        for (const auto& bp : gp.bloodParticles)
        {
            DrawUnitBox(ctx, objectCB, fallbackWhite,
                XMMatrixScaling(bp.size, bp.size, bp.size) * XMMatrixTranslation(bp.pos.x, bp.pos.y, bp.pos.z),
                bloodMat, false);
        }
        for (const auto& bd : gp.bloodDecals)
        {
            float r = bd.radius * std::clamp(bd.life / 4.0f, 0.2f, 1.0f);
            DrawUnitBox(ctx, objectCB, fallbackWhite,
                XMMatrixScaling(r, 0.03f, r) * XMMatrixTranslation(bd.pos.x, bd.pos.y, bd.pos.z),
                bloodMat, false);
        }
    }

    // 4a3. Street Coins & Glowing Rooftop/Alley Cash Stashes!
    if (!transparentPass)
    {
        for (const auto& cp : gp.cashPickups)
        {
            if (cp.collected) continue;
            float sc = cp.isStash ? 0.95f : 0.45f;
            XMMATRIX w = XMMatrixScaling(sc, sc * 0.65f, sc) * XMMatrixTranslation(cp.pos.x, cp.pos.y + sc * 0.4f, cp.pos.z);
            DrawUnitBox(ctx, objectCB, fallbackWhite, w, m_materials[static_cast<int>(StaticMatBucket::GoldAccent)], shadowPass);
        }
    }

    // 4b0. Tall Glowing Colosseum Battle Arena Sky Pillar (visible from blocks away!)
    if (!shadowPass && transparentPass)
    {
        PbrMaterial arenaBeam = m_materials[static_cast<int>(StaticMatBucket::Glass)];
        arenaBeam.baseColorFactor = { 0.98f, 0.22f, 0.58f, 0.28f };
        arenaBeam.emissiveBoost = 2.4f;
        DrawUnitBox(ctx, objectCB, fallbackWhite,
            XMMatrixScaling(2.4f, 70.0f, 2.4f) * XMMatrixTranslation(gp.arenaCenter.x, 35.0f, gp.arenaCenter.z),
            arenaBeam, false);
    }

    // 4b. Subtle Gold Career Mission Beacon (optional GTA-style mission marker in world)
    if (gp.careerChapter >= 0 && gp.careerChapter < static_cast<int>(gp.careerChapters.size()))
    {
        const auto& ch = gp.careerChapters[gp.careerChapter];
        if (!shadowPass && !transparentPass)
        {
            DrawUnitBox(ctx, objectCB, fallbackWhite,
                XMMatrixScaling(3.2f, 0.18f, 3.2f) * XMMatrixTranslation(ch.markerPos.x, 0.10f, ch.markerPos.z),
                m_materials[static_cast<int>(StaticMatBucket::GoldAccent)], shadowPass);
        }
        if (!shadowPass && transparentPass)
        {
            PbrMaterial beaconMat = m_materials[static_cast<int>(StaticMatBucket::Glass)];
            beaconMat.baseColorFactor = { 1.0f, 0.84f, 0.22f, 0.34f };
            beaconMat.emissiveBoost = 1.6f;
            DrawUnitBox(ctx, objectCB, fallbackWhite,
                XMMatrixScaling(1.2f, 18.0f, 1.2f) * XMMatrixTranslation(ch.markerPos.x, 9.0f, ch.markerPos.z),
                beaconMat, shadowPass);
        }
    }

    // 5. Wild Dinosaurs (predators switch to Run animation when chasing!)
    for (const auto& wd : gp.wildDinos)
    {
        if (wd.tamed) continue;
        GltfModel* mdl = GetSpeciesModel(gp, wd.speciesIdx);
        if (!mdl || !mdl->IsLoaded()) continue;
        const auto& sp = gp.species[std::clamp(wd.speciesIdx, 0, static_cast<int>(gp.species.size()) - 1)];
        int anim = mdl->FindAnimation(wd.aggro ? "run" : "walk");
        mdl->UpdateAnimation(anim, wd.animTime);
        float nativeH = std::max(mdl->GetHeight(), 0.1f);
        float sc = sp.targetHeight / nativeH;
        XMFLOAT4 tint = { sp.tint.x, sp.tint.y, sp.tint.z, 1.0f };
        if (wd.aggro) { tint.x *= 1.15f; tint.y *= 0.88f; tint.z *= 0.85f; }
        XMMATRIX w = XMMatrixScaling(sc, sc, sc) * XMMatrixRotationY(wd.yaw) * XMMatrixTranslation(wd.pos.x, 0.0f, wd.pos.z);
        mdl->Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, tint);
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
            bool mounted = (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()));
            int anim = mounted ? (m_playerRide >= 0 ? m_playerRide : (m_playerIdle >= 0 ? m_playerIdle : 0))
                               : (p.isMoving ? (m_playerWalk >= 0 ? m_playerWalk : 0) : (m_playerIdle >= 0 ? m_playerIdle : 0));
            m_playerModel.UpdateAnimation(anim, p.animTime);

            UpperBodyPose ubp;
            int magIdx = GameplayState::GetWeaponMagIndex(p.equippedTool);
            if (p.reloadTimer > 0.0f)
            {
                ubp.active = true;
                ubp.armREuler = { -0.75f, 0.35f, 0.0f };
                ubp.foreArmREuler = { -0.65f, 0.0f, 0.0f };
                ubp.armLEuler = { -0.85f, -0.35f, 0.0f };
            }
            else if (magIdx >= 0)
            {
                ubp.active = true;
                float kick = p.weaponRecoil * 0.38f;
                float aimLift = p.isAiming ? -1.42f : -1.05f;
                ubp.armREuler = { aimLift - kick, 0.0f, 0.0f };
                ubp.foreArmREuler = { -0.18f, 0.0f, 0.0f };
                ubp.armLEuler = { aimLift * 0.85f - kick * 0.5f, -0.32f, 0.0f };
            }
            else if (p.attackFlash > 0.0f)
            {
                ubp.active = true;
                float sw = std::sin((0.25f - p.attackFlash) * 18.0f) * 1.4f;
                ubp.armREuler = { -1.25f + sw, 0.15f, 0.0f };
                ubp.chestEuler = { 0.12f, sw * 0.25f, 0.0f };
            }
            else if (p.careActionTimer > 0.0f)
            {
                ubp.active = true;
                ubp.armREuler = { -1.1f + std::sin(p.careActionTimer * 12.0f) * 0.25f, 0.0f, 0.0f };
            }
            if (ubp.active) m_playerModel.ApplyUpperBodyPose(ubp);

            XMFLOAT3 saddlePos = p.pos;
            XMFLOAT3 riderPos = p.pos;
            XMMATRIX bank = XMMatrixIdentity();
            if (mounted)
            {
                saddlePos = gp.GetDinoSaddleWorldPos(p.dinos[p.ridingDinoIdx]);
                // Ride clip drops Hips to y=0.56 (seat bottom ~0.50 above mesh origin),
                // so placing mesh origin at saddlePos.y - 0.34 puts pelvis flush on top of the saddle!
                riderPos = { saddlePos.x, saddlePos.y - 0.34f, saddlePos.z };
                if (p.isFlying)
                    bank = XMMatrixRotationZ(p.flightRoll) * XMMatrixRotationX(p.flightPitch);
            }
            XMMATRIX downed = (p.respawnTimer > 0.0f) ? (XMMatrixRotationX(1.52f) * XMMatrixTranslation(0.0f, 0.28f, 0.0f)) : XMMatrixIdentity();
            XMMATRIX w = downed * bank * XMMatrixRotationY(p.yaw + 3.14159f) * XMMatrixTranslation(riderPos.x, riderPos.y, riderPos.z);
            HumanAppearance playerApp = MakePlayerAppearance(p);
            if (!(p.cameraMode == 3 && !shadowPass))
                m_playerModel.Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, { 1, 1, 1, 1 }, &playerApp);

            if (!transparentPass && p.equippedTool != ToolSlot::HandsRoar && p.respawnTimer <= 0.0f)
            {
                float handY = mounted ? 0.82f : 1.18f;
                XMMATRIX handW = XMMatrixTranslation(0.32f, handY, 0.28f) * bank * XMMatrixRotationY(p.yaw) * XMMatrixTranslation(riderPos.x, riderPos.y, riderPos.z);
                DrawHeldWeapon(ctx, objectCB, fallbackWhite, handW, p.equippedTool, shadowPass);
            }

            // Per-player 3D Hat Style (1=Baseball Cap, 2=Beanie, 3=Cowboy Hat)
            if (p.hatStyle > 0 && !transparentPass)
            {
                PbrMaterial hatMat;
                hatMat.roughnessFactor = 0.72f;
                float hatYOffset = mounted ? -0.38f : 0.0f;
                XMMATRIX headBase = downed * bank * XMMatrixRotationY(p.yaw) * XMMatrixTranslation(riderPos.x, riderPos.y + hatYOffset, riderPos.z);
                if (p.hatStyle == 1) // Baseball Cap (crown + forward brim)
                {
                    hatMat.baseColorFactor = playerApp.jacket;
                    DrawUnitBox(ctx, objectCB, fallbackWhite,
                        XMMatrixScaling(0.24f, 0.11f, 0.25f) * XMMatrixTranslation(0.0f, 1.77f, 0.0f) * headBase, hatMat, shadowPass);
                    DrawUnitBox(ctx, objectCB, fallbackWhite,
                        XMMatrixScaling(0.22f, 0.03f, 0.16f) * XMMatrixTranslation(0.0f, 1.73f, 0.15f) * headBase, hatMat, shadowPass);
                }
                else if (p.hatStyle == 2) // Knit Beanie
                {
                    hatMat.baseColorFactor = { std::min(1.0f, playerApp.jacket.x * 0.85f + 0.15f),
                                               std::min(1.0f, playerApp.jacket.y * 0.85f + 0.15f),
                                               std::min(1.0f, playerApp.jacket.z * 0.85f + 0.15f), 1.0f };
                    DrawUnitBox(ctx, objectCB, fallbackWhite,
                        XMMatrixScaling(0.23f, 0.14f, 0.24f) * XMMatrixTranslation(0.0f, 1.79f, 0.0f) * headBase, hatMat, shadowPass);
                    DrawUnitBox(ctx, objectCB, fallbackWhite,
                        XMMatrixScaling(0.16f, 0.07f, 0.16f) * XMMatrixTranslation(0.0f, 1.87f, -0.02f) * headBase, hatMat, shadowPass);
                }
                else if (p.hatStyle == 3) // Cowboy Hat (wide brim + tall crown)
                {
                    hatMat.baseColorFactor = { 0.46f, 0.29f, 0.15f, 1.0f };
                    DrawUnitBox(ctx, objectCB, fallbackWhite,
                        XMMatrixScaling(0.46f, 0.04f, 0.48f) * XMMatrixTranslation(0.0f, 1.76f, 0.0f) * headBase, hatMat, shadowPass);
                    DrawUnitBox(ctx, objectCB, fallbackWhite,
                        XMMatrixScaling(0.22f, 0.16f, 0.26f) * XMMatrixTranslation(0.0f, 1.85f, 0.0f) * headBase, hatMat, shadowPass);
                }
            }

            // Visible leather saddle & side saddlebags seated flush on the mounted dinosaur's back!
            if (mounted && !transparentPass)
            {
                PbrMaterial leatherMat;
                leatherMat.baseColorFactor = { 0.38f, 0.21f, 0.10f, 1.0f };
                leatherMat.roughnessFactor = 0.72f;
                XMMATRIX seatW = XMMatrixScaling(0.88f, 0.22f, 1.08f) * bank * XMMatrixRotationY(p.yaw)
                    * XMMatrixTranslation(saddlePos.x, saddlePos.y + 0.07f, saddlePos.z);
                DrawUnitBox(ctx, objectCB, fallbackWhite, seatW, leatherMat, shadowPass);

                float sideX = std::cos(p.yaw) * 0.52f;
                float sideZ = -std::sin(p.yaw) * 0.52f;
                PbrMaterial bagMat;
                bagMat.baseColorFactor = { 0.52f, 0.32f, 0.16f, 1.0f };
                bagMat.roughnessFactor = 0.78f;
                for (float sgn : { -1.0f, 1.0f })
                {
                    XMMATRIX bagW = XMMatrixScaling(0.26f, 0.40f, 0.52f) * bank * XMMatrixRotationY(p.yaw)
                        * XMMatrixTranslation(saddlePos.x + sideX * sgn, saddlePos.y - 0.16f, saddlePos.z + sideZ * sgn);
                    DrawUnitBox(ctx, objectCB, fallbackWhite, bagW, bagMat, shadowPass);
                }
            }
        }

        // Owned dinosaurs (supports 3D flying altitude & smooth banking roll/pitch for Pteranodon!)
        for (size_t di = 0; di < p.dinos.size(); ++di)
        {
            const auto& d = p.dinos[di];
            if (d.isEgg)
            {
                if (!transparentPass)
                {
                    if (m_eggModel.IsLoaded())
                    {
                        XMMATRIX ew = XMMatrixScaling(0.85f, 0.85f, 0.85f) * XMMatrixTranslation(d.pos.x, d.pos.y + 0.06f, d.pos.z);
                        m_eggModel.Draw(ctx, objectCB, boneCB, ew, fallbackWhite, shadowPass, false, { 1, 1, 1, 1 });
                    }
                    else
                    {
                        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.55f, 0.75f, 0.55f) * XMMatrixTranslation(d.pos.x, d.pos.y + 0.38f, d.pos.z), m_materials[static_cast<int>(StaticMatBucket::ArenaStone)], shadowPass);
                    }
                }
                continue;
            }
            GltfModel* mdl = GetSpeciesModel(gp, d.speciesIdx);
            if (!mdl || !mdl->IsLoaded()) continue;
            const auto& sp = gp.species[std::clamp(d.speciesIdx, 0, static_cast<int>(gp.species.size()) - 1)];
            bool isThisRiddenFlyer = (static_cast<int>(di) == p.ridingDinoIdx && p.isFlying);
            int anim = mdl->FindAnimation(isThisRiddenFlyer ? "run" : "walk");
            mdl->UpdateAnimation(anim, d.animTime * (isThisRiddenFlyer ? 1.6f : 1.0f));
            float nativeH = std::max(mdl->GetHeight(), 0.1f);
            float sc = gp.GetDinoEffectiveHeight(d) / nativeH;
            XMFLOAT4 tint = { sp.tint.x, sp.tint.y, sp.tint.z, 1.0f };
            if (d.armorTier > 0) { tint.x *= 1.08f; tint.y *= 1.04f; tint.z *= 0.96f; }
            XMMATRIX bank = isThisRiddenFlyer ? (XMMatrixRotationZ(p.flightRoll) * XMMatrixRotationX(p.flightPitch)) : XMMatrixIdentity();
            XMMATRIX w = XMMatrixScaling(sc, sc, sc) * bank * XMMatrixRotationY(d.yaw) * XMMatrixTranslation(d.pos.x, d.pos.y, d.pos.z);
            mdl->Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, tint);
        }

        // Active Arena NPC opponents (supports 1..6 simultaneous fighters!)
        if (p.arenaActive && p.arenaBattleType != 1)
        {
            for (const auto& nf : p.arenaNpcs)
            {
                if (nf.hp <= 0.0f) continue;
                GltfModel* mdl = GetSpeciesModel(gp, nf.speciesIdx);
                if (!mdl || !mdl->IsLoaded()) continue;
                const auto& sp = gp.species[std::clamp(nf.speciesIdx, 0, static_cast<int>(gp.species.size()) - 1)];
                mdl->UpdateAnimation(mdl->FindAnimation("run"), nf.animTime);
                float nativeH = std::max(mdl->GetHeight(), 0.1f);
                float sc = sp.targetHeight / nativeH;
                XMMATRIX w = XMMatrixScaling(sc, sc, sc) * XMMatrixRotationY(nf.yaw) * XMMatrixTranslation(nf.pos.x, 0.0f, nf.pos.z);
                mdl->Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, { 1.18f, 0.76f, 0.74f, 1.0f });
            }
        }
    }

    // 7. Combat & Destruction VFX: Muzzle Flashes, Tracers, Flying 3D RPG Rockets, Dust, Sparks & Multi-Stage Explosions!
    if (!shadowPass && !transparentPass)
    {
        PbrMaterial flashMat; flashMat.baseColorFactor = { 1.0f, 0.90f, 0.38f, 1.0f }; flashMat.emissiveBoost = 5.5f;
        for (const auto& mf : gp.muzzleFlashes)
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(mf.size, mf.size, mf.size) * XMMatrixTranslation(mf.pos.x, mf.pos.y, mf.pos.z), flashMat, false);

        for (const auto& bt : gp.bulletTracers)
        {
            PbrMaterial trMat; trMat.baseColorFactor = bt.color; trMat.emissiveBoost = bt.isRocket ? 4.2f : 3.2f;
            float yaw = std::atan2(bt.vel.x, bt.vel.z);
            float thick = bt.isRocket ? 0.22f : 0.07f;
            DrawUnitBox(ctx, objectCB, fallbackWhite,
                XMMatrixScaling(thick, thick, bt.length) * XMMatrixRotationY(yaw) * XMMatrixTranslation(bt.pos.x, bt.pos.y, bt.pos.z),
                trMat, false);
        }

        for (const auto& sp : gp.impactSparks)
        {
            PbrMaterial spMat; spMat.baseColorFactor = sp.color; spMat.emissiveBoost = 3.5f;
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(sp.size, sp.size, sp.size) * XMMatrixTranslation(sp.pos.x, sp.pos.y, sp.pos.z), spMat, false);
        }

        PbrMaterial dustMat; dustMat.baseColorFactor = { 0.72f, 0.68f, 0.62f, 1.0f }; dustMat.roughnessFactor = 0.95f;
        for (const auto& dp : gp.dustPlumes)
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(dp.size, dp.size * 0.85f, dp.size) * XMMatrixTranslation(dp.pos.x, dp.pos.y, dp.pos.z), dustMat, false);

        for (const auto& ex : gp.explosions)
        {
            float t = std::clamp(ex.age / std::max(ex.maxAge, 0.1f), 0.0f, 1.0f);
            float r = ex.maxRadius * (0.25f + t * 0.85f) * (1.0f - t * 0.35f);
            PbrMaterial fireMat;
            fireMat.baseColorFactor = (t < 0.45f) ? XMFLOAT4{ 1.0f, 0.62f, 0.12f, 1.0f } : XMFLOAT4{ 0.32f, 0.28f, 0.26f, 1.0f };
            fireMat.emissiveBoost = (t < 0.45f) ? 5.0f : 0.4f;
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(r, r * 0.9f, r) * XMMatrixTranslation(ex.pos.x, ex.pos.y + r * 0.35f, ex.pos.z), fireMat, false);
        }
    }
}
