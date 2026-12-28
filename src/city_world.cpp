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

void CityWorld::AddStorefrontSign(
    BucketBuild buckets[],
    const XMFLOAT3& center,
    float width,
    float height,
    int faceDir,
    int atlasIdx)
{
    int idx = std::clamp(atlasIdx, 0, 47);
    int col = idx % 4;
    int row = idx / 4;
    float u0 = (static_cast<float>(col) + 0.015f) / 4.0f;
    float u1 = (static_cast<float>(col + 1) - 0.015f) / 4.0f;
    float v0 = (static_cast<float>(row) + 0.015f) / 12.0f;
    float v1 = (static_cast<float>(row + 1) - 0.015f) / 12.0f;

    auto& b = buckets[static_cast<int>(StaticMatBucket::StorefrontSign)];
    uint32_t base = static_cast<uint32_t>(b.verts.size());
    float hw = width * 0.5f, hh = height * 0.5f;

    XMFLOAT3 nrm = { 0, 0, 1 }, right = { -1, 0, 0 };
    // DirectX LH with D3D11_CULL_BACK + FrontCounterClockwise=FALSE:
    // viewer-right looking at +nrm face is cross(up, -nrm), making (0,1,2) & (0,2,3) front-facing CW & un-mirrored!
    if (faceDir == 0)      { nrm = {  0, 0,  1 }; right = { -1, 0,  0 }; }
    else if (faceDir == 1) { nrm = {  0, 0, -1 }; right = {  1, 0,  0 }; }
    else if (faceDir == 2) { nrm = {  1, 0,  0 }; right = {  0, 0,  1 }; }
    else                   { nrm = { -1, 0,  0 }; right = {  0, 0, -1 }; }

    XMFLOAT3 pts[4] = {
        { center.x - right.x * hw, center.y + hh, center.z - right.z * hw },
        { center.x + right.x * hw, center.y + hh, center.z + right.z * hw },
        { center.x + right.x * hw, center.y - hh, center.z + right.z * hw },
        { center.x - right.x * hw, center.y - hh, center.z - right.z * hw },
    };
    XMFLOAT2 uvs[4] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
    for (int i = 0; i < 4; ++i)
    {
        PbrVertex v = {};
        v.pos = pts[i]; v.normal = nrm; v.uv = uvs[i]; v.tangent = { right.x, 0.0f, right.z, 1.0f };
        b.verts.push_back(v);
    }
    b.indices.push_back(base + 0); b.indices.push_back(base + 1); b.indices.push_back(base + 2);
    b.indices.push_back(base + 0); b.indices.push_back(base + 2); b.indices.push_back(base + 3);
    // Place dark steel sign cabinet strictly BEHIND the textured sign face (0.16m behind center, depth 0.16m -> cabinet front at -0.08m, sign face 0.08m proud, zero z-fighting)
    XMFLOAT3 backSize = (faceDir <= 1) ? XMFLOAT3{ width + 0.28f, height + 0.28f, 0.16f } : XMFLOAT3{ 0.16f, height + 0.28f, width + 0.28f };
    AddBatchedBox(buckets, StaticMatBucket::LampPole, { center.x - nrm.x * 0.16f, center.y, center.z - nrm.z * 0.16f }, backSize, false);
}

void CityWorld::AddPitchedRoof(
    BucketBuild buckets[],
    StaticMatBucket bucket,
    const XMFLOAT3& baseCenter,
    float width,
    float ridgeHeight,
    float depth,
    bool ridgeAlongX)
{
    auto& b = buckets[static_cast<int>(bucket)];
    float hw = width * 0.5f, hd = depth * 0.5f;
    float y0 = baseCenter.y, y1 = baseCenter.y + ridgeHeight;
    float cx = baseCenter.x, cz = baseCenter.z;
    auto pushTri = [&](XMFLOAT3 p0, XMFLOAT3 p1, XMFLOAT3 p2, XMFLOAT2 uv0, XMFLOAT2 uv1, XMFLOAT2 uv2) {
        XMVECTOR v0 = XMLoadFloat3(&p0), v1 = XMLoadFloat3(&p1), v2 = XMLoadFloat3(&p2);
        XMVECTOR n = XMVector3Normalize(XMVector3Cross(XMVectorSubtract(v1, v0), XMVectorSubtract(v2, v0)));
        XMFLOAT3 nf; XMStoreFloat3(&nf, n);
        uint32_t base = static_cast<uint32_t>(b.verts.size());
        XMFLOAT3 pts[3] = { p0, p1, p2 };
        XMFLOAT2 uvs[3] = { uv0, uv1, uv2 };
        for (int i = 0; i < 3; ++i)
        {
            PbrVertex v = {}; v.pos = pts[i]; v.normal = nf; v.uv = uvs[i]; v.tangent = { 1, 0, 0, 1 };
            b.verts.push_back(v);
        }
        b.indices.push_back(base); b.indices.push_back(base + 1); b.indices.push_back(base + 2);
    };
    // v4.5.0: Verified outward-facing DX11 CW winding on every roof slope & gable (zero see-through roofs!)
    if (ridgeAlongX)
    {
        XMFLOAT3 bl{ cx - hw, y0, cz - hd }, br{ cx + hw, y0, cz - hd };
        XMFLOAT3 fl{ cx - hw, y0, cz + hd }, fr{ cx + hw, y0, cz + hd };
        XMFLOAT3 rl{ cx - hw, y1, cz },      rr{ cx + hw, y1, cz };
        // Front slope (+Z, +Y outward normal)
        pushTri(fl, fr, rr, {0,1}, {width*0.25f,1}, {width*0.25f,0});
        pushTri(fl, rr, rl, {0,1}, {width*0.25f,0}, {0,0});
        // Back slope (-Z, +Y outward normal)
        pushTri(br, bl, rl, {0,1}, {width*0.25f,1}, {width*0.25f,0});
        pushTri(br, rl, rr, {0,1}, {width*0.25f,0}, {0,0});
        // Left (-X) & Right (+X) gables outward normals
        pushTri(bl, fl, rl, {0,1}, {1,1}, {0.5f,0});
        pushTri(fr, br, rr, {0,1}, {1,1}, {0.5f,0});
    }
    else
    {
        XMFLOAT3 bl{ cx - hw, y0, cz - hd }, br{ cx + hw, y0, cz - hd };
        XMFLOAT3 fl{ cx - hw, y0, cz + hd }, fr{ cx + hw, y0, cz + hd };
        XMFLOAT3 rb{ cx, y1, cz - hd },      rf{ cx, y1, cz + hd };
        // Right slope (+X, +Y outward normal)
        pushTri(fr, br, rb, {0,1}, {depth*0.25f,1}, {depth*0.25f,0});
        pushTri(fr, rb, rf, {0,1}, {depth*0.25f,0}, {0,0});
        // Left slope (-X, +Y outward normal)
        pushTri(bl, fl, rf, {0,1}, {depth*0.25f,1}, {depth*0.25f,0});
        pushTri(bl, rf, rb, {0,1}, {depth*0.25f,0}, {0,0});
        // Front (+Z) & Back (-Z) gables outward normals
        pushTri(fl, fr, rf, {0,1}, {1,1}, {0.5f,0});
        pushTri(br, bl, rb, {0,1}, {1,1}, {0.5f,0});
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
    m_quadVB.Reset();
    m_quadIB.Reset();
    m_skySRV.Reset();
    m_smokeSRV.Reset();
    m_contactShadowSRV.Reset();

    // Recreate the model objects so Load() starts from empty state (Load appends
    // primitives/nodes when called again on an already-loaded model).
    m_playerModel = GltfModel{};
    for (auto& cm : m_citizenModels) cm = GltfModel{};
    m_eggModel = GltfModel{};
    m_saddleModel = GltfModel{};
    for (auto& gm : m_gunModels) gm = GltfModel{};
    for (int ci = 0; ci < 12; ++ci) m_carModels[ci] = GltfModel{};
    for (int pi = 0; pi < static_cast<int>(WorldPropKind::Count); ++pi) m_worldPropModels[pi] = GltfModel{};
    m_worldProps.clear();
    m_dinoModels.clear();
    m_playerIdle = m_playerWalk = m_playerRun = m_playerRide = -1;
}

void CityWorld::RebuildStaticCityGeometry(ID3D11Device* device, const AssetResolver& resolver, GameplayState& gp)
{
    // ================================================================
    // BUILD BATCHED MULTI-BLOCK CITY GEOMETRY
    // ================================================================
    for (int i = 0; i < static_cast<int>(StaticMatBucket::Count); ++i) { m_batches[i].vb.Reset(); m_batches[i].ib.Reset(); m_batches[i].indexCount = 0; }
    m_worldProps.clear();
    BucketBuild buckets[static_cast<int>(StaticMatBucket::Count)];
    m_colliders.clear();
    m_cameraOccluders.clear();
    m_buildingDoors.clear();
    int okcBldSerial = 0;
    bool populateDestructibles = gp.destructibleBuildings.empty();

    // ================================================================
    // REAL OKLAHOMA CITY 3D WORLD (1000m x 1000m, aligned 1:1 with okc_satellite.jpg!)
    // ================================================================
    // v2.5: Seamless Tessellated Rolling OKC Terrain Heightfield (60x60 SatelliteGround over [-750..+750] + seamless outer strips!)
    auto addTerrainGrid = [&](BucketBuild& bucket, float x0, float x1, float z0, float z1, int nx, int nz, bool satUV) {
        uint32_t base = static_cast<uint32_t>(bucket.verts.size());
        const float eps = 2.0f;
        for (int iz = 0; iz <= nz; ++iz)
        {
            float tz = static_cast<float>(iz) / static_cast<float>(nz);
            float wz = z0 + (z1 - z0) * tz;
            for (int ix = 0; ix <= nx; ++ix)
            {
                float tx = static_cast<float>(ix) / static_cast<float>(nx);
                float wx = x0 + (x1 - x0) * tx;
                float wy = physics::GetTerrainHeight(wx, wz);
                float hxL = physics::GetTerrainHeight(wx - eps, wz);
                float hxR = physics::GetTerrainHeight(wx + eps, wz);
                float hzD = physics::GetTerrainHeight(wx, wz - eps);
                float hzU = physics::GetTerrainHeight(wx, wz + eps);
                float nxv = (hxL - hxR) / (2.0f * eps);
                float nzv = (hzD - hzU) / (2.0f * eps);
                float nLen = std::sqrt(nxv * nxv + 1.0f + nzv * nzv);
                PbrVertex v = {};
                v.pos = { wx, wy, wz };
                v.normal = { nxv / nLen, 1.0f / nLen, nzv / nLen };
                v.uv = XMFLOAT2{ wx * 0.085f, wz * 0.085f }; (void)satUV;
                v.tangent = { 1.0f, 0.0f, 0.0f, 1.0f };
                bucket.verts.push_back(v);
            }
        }
        uint32_t stride = static_cast<uint32_t>(nx + 1);
        for (int iz = 0; iz < nz; ++iz)
        {
            for (int ix = 0; ix < nx; ++ix)
            {
                uint32_t v00 = base + static_cast<uint32_t>(iz) * stride + static_cast<uint32_t>(ix);
                uint32_t v10 = v00 + 1;
                uint32_t v01 = v00 + stride;
                uint32_t v11 = v01 + 1;
                bucket.indices.push_back(v00); bucket.indices.push_back(v11); bucket.indices.push_back(v10);
                bucket.indices.push_back(v00); bucket.indices.push_back(v01); bucket.indices.push_back(v11);
            }
        }
    };
    addTerrainGrid(buckets[static_cast<int>(StaticMatBucket::SatelliteGround)], -750.0f, 750.0f, -750.0f, 750.0f, 150, 150, true);
    // Seamless outer rolling OKC hills strictly outside [-750..+750], sharing exact 10m boundary vertices (ZERO overlap, ZERO seams!)
    {
        auto& gb = buckets[static_cast<int>(StaticMatBucket::Grass)];
        addTerrainGrid(gb, -1150.0f,  1150.0f, -1450.0f, -750.0f, 230, 35, false); // North (Heritage Hills / State Capitol)
        addTerrainGrid(gb, -1150.0f,  -750.0f,  -750.0f,  750.0f,  20, 150, false); // West (Wheeler District)
        addTerrainGrid(gb,   750.0f,  1150.0f,  -750.0f,  750.0f,  20, 150, false); // East
        addTerrainGrid(gb, -1150.0f,  1150.0f,   750.0f,  1450.0f, 230, 35, false); // South
    }

    // 1.5x Major OKC Arterials (-540..+540) + 3D Intersection Street Sign Poles!
    // v4.3.0 fix: intersection sign poles placed on the 1:1 road grid (physics::kOkcRoadCoords)
    const float (&okcAvenues)[15] = physics::kOkcRoadCoords;
    for (float ax : okcAvenues)
    {
        for (float az : okcAvenues)
        {
            float sx = ax + 15.2f, sz = az - 15.2f;
            float sy = physics::GetTerrainHeight(sx, sz);
            AddBatchedBox(buckets, StaticMatBucket::LampPole,   { sx, sy + 2.2f, sz }, { 0.14f, 4.4f, 0.14f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Foliage,    { sx, sy + 4.15f, sz }, { 1.65f, 0.34f, 0.12f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Foliage,    { sx, sy + 3.78f, sz }, { 0.12f, 0.34f, 1.65f }, false);
            AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { sx, sy + 4.15f, sz + 0.07f }, { 1.35f, 0.12f, 0.03f }, false);
            AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { sx + 0.07f, sy + 3.78f, sz }, { 0.03f, 0.12f, 1.35f }, false);
        }
    }

    auto AddLandBox = [&](StaticMatBucket b, XMFLOAT3 c, XMFLOAT3 s, bool col) {
        float gy = physics::GetTerrainHeight(c.x, c.z);
        AddBatchedBox(buckets, b, { c.x, c.y + gy, c.z }, s, col);
    };
    auto AddLandSign = [&](XMFLOAT3 c, float w, float h, int dir, int idx) {
        float gy = physics::GetTerrainHeight(c.x, c.z);
        AddStorefrontSign(buckets, { c.x, c.y + gy, c.z }, w, h, dir, idx);
    };
    // 1. DEVON ENERGY CENTER (-412.5, -457.5): Real-world ~248m OKC landmark skyscraper (landable roof!)
    {
        float x = gp.devonTowerPos.x, z = gp.devonTowerPos.z;
        AddLandBox(StaticMatBucket::Concrete,   { x, 0.03f, z },  { 68.0f, 0.06f, 68.0f }, false);
        AddLandBox(StaticMatBucket::Concrete,   { x, 9.0f, z },   { 52.0f, 18.0f, 46.0f }, true);
        AddLandBox(StaticMatBucket::Glass,      { x, 62.0f, z },  { 42.0f, 88.0f, 36.0f }, true);
        AddLandBox(StaticMatBucket::Glass,      { x, 140.0f, z }, { 34.0f, 70.0f, 29.0f }, true);
        AddLandBox(StaticMatBucket::Glass,      { x, 206.0f, z }, { 26.0f, 66.0f, 22.0f }, true);
        AddLandBox(StaticMatBucket::Concrete,   { x, 240.0f, z }, { 26.5f, 2.0f, 22.5f }, true);
        // Real matte tar-and-gravel roof deck + concrete parapet + HVAC + painted concrete Helipad on Devon Tower!
        AddLandBox(StaticMatBucket::Asphalt,    { x, 241.15f, z }, { 24.8f, 0.30f, 20.8f }, false);
        AddLandBox(StaticMatBucket::Concrete,   { x, 241.65f, z + 10.8f }, { 26.5f, 1.3f, 0.8f }, false);
        AddLandBox(StaticMatBucket::Concrete,   { x, 241.65f, z - 10.8f }, { 26.5f, 1.3f, 0.8f }, false);
        AddLandBox(StaticMatBucket::Concrete,   { x + 12.8f, 241.65f, z }, { 0.8f, 1.3f, 22.0f }, false);
        AddLandBox(StaticMatBucket::Concrete,   { x - 12.8f, 241.65f, z }, { 0.8f, 1.3f, 22.0f }, false);
        AddLandBox(StaticMatBucket::Concrete,   { x, 241.36f, z }, { 12.0f, 0.16f, 12.0f }, false);
        AddLandBox(StaticMatBucket::GoldAccent, { x - 2.2f, 241.48f, z }, { 0.9f, 0.08f, 6.2f }, false);
        AddLandBox(StaticMatBucket::GoldAccent, { x + 2.2f, 241.48f, z }, { 0.9f, 0.08f, 6.2f }, false);
        AddLandBox(StaticMatBucket::GoldAccent, { x,        241.48f, z }, { 4.4f, 0.08f, 0.9f }, false);
        AddLandBox(StaticMatBucket::LampPole,   { x - 8.5f, 242.1f, z - 6.5f }, { 3.2f, 1.8f, 2.6f }, false);
        AddLandBox(StaticMatBucket::LampPole,   { x + 8.5f, 242.0f, z - 6.5f }, { 2.6f, 1.6f, 2.2f }, false);
        AddLandSign({ x, 13.5f, z + 23.3f }, 18.0f, 4.2f, 0, 2);
        AddLandSign({ x, 13.5f, z - 23.3f }, 18.0f, 4.2f, 1, 2);
    }

    // 2. MYRIAD BOTANICAL GARDENS & CRYSTAL BRIDGE (-305, -155)
    {
        float x = gp.myriadPos.x, z = gp.myriadPos.z;
        AddLandBox(StaticMatBucket::Grass,      { x, 0.03f, z }, { 76.0f, 0.08f, 72.0f }, false);
        AddLandBox(StaticMatBucket::Water,      { x, 0.09f, z + 10.0f }, { 38.0f, 0.10f, 22.0f }, false);
        AddLandBox(StaticMatBucket::Glass,      { x, 6.5f, z + 10.0f }, { 34.0f, 10.5f, 11.5f }, true);
        AddLandBox(StaticMatBucket::PaintWhite, { x, 12.0f, z + 10.0f }, { 35.0f, 0.6f, 12.0f }, false);
        for (float rx = -14.0f; rx <= 14.0f; rx += 7.0f)
            AddLandBox(StaticMatBucket::PaintWhite, { x + rx, 6.5f, z + 10.0f }, { 0.55f, 11.2f, 12.2f }, false);
    }

    // 3. SCISSORTAIL PARK & PAVILION (v4.1.0: all pavilion roofs & walkways grounded with solid columns!)
    {
        float x = gp.scissortailPos.x, z = gp.scissortailPos.z;
        AddLandBox(StaticMatBucket::Grass,      { x, 0.03f, z }, { 96.0f, 0.08f, 92.0f }, false);
        AddLandBox(StaticMatBucket::Water,      { x - 18.0f, 0.08f, z - 12.0f }, { 32.0f, 0.08f, 20.0f }, false);
        AddLandBox(StaticMatBucket::Concrete,   { x + 16.0f, 1.0f, z - 14.0f }, { 22.0f, 2.0f, 14.0f }, true);
        // 4 grounded concrete columns supporting the Scissortail stage canopy (zero floating roof!)
        for (float cx : { -9.5f, 9.5f })
            for (float cz : { -5.8f, 5.8f })
                AddLandBox(StaticMatBucket::Concrete, { x + 16.0f + cx, 4.4f, z - 14.0f + cz }, { 0.85f, 5.6f, 0.85f }, false);
        AddLandBox(StaticMatBucket::GoldAccent, { x + 16.0f, 7.5f, z - 14.0f }, { 24.0f, 0.7f, 15.0f }, false);
        // Grounded Scissortail park promenade plaza (no floating glowing sky blocks!)
        float bx = x, bz = 195.0f;
        AddLandBox(StaticMatBucket::Concrete,   { bx, 0.03f, bz }, { 14.0f, 0.06f, 44.0f }, false);
        AddLandBox(StaticMatBucket::PaintWhite, { bx - 6.2f, 3.2f, bz }, { 0.7f, 6.4f, 0.7f }, false);
        AddLandBox(StaticMatBucket::PaintWhite, { bx + 6.2f, 3.2f, bz }, { 0.7f, 6.4f, 0.7f }, false);
        AddLandBox(StaticMatBucket::PaintWhite, { bx, 6.5f, bz }, { 13.4f, 0.6f, 1.0f }, false);
    }

    // 4. BRICKTOWN & BRICKTOWN CANAL (272, -60)
    {
        float x = gp.bricktownPos.x, z = gp.bricktownPos.z;
        AddLandBox(StaticMatBucket::Water,      { x, 0.06f, z }, { 16.0f, 0.12f, 210.0f }, false);
        AddLandBox(StaticMatBucket::Concrete,   { x - 11.0f, 0.04f, z }, { 6.0f, 0.08f, 212.0f }, false);
        AddLandBox(StaticMatBucket::Concrete,   { x + 11.0f, 0.04f, z }, { 6.0f, 0.08f, 212.0f }, false);
        for (float bz : { z - 58.0f, z, z + 58.0f })
        {
            AddLandBox(StaticMatBucket::Brick,      { x, 1.2f, bz }, { 26.0f, 0.7f, 7.5f }, false);
            AddLandBox(StaticMatBucket::GoldAccent, { x, 2.2f, bz - 3.6f }, { 26.0f, 0.5f, 0.4f }, false);
            AddLandBox(StaticMatBucket::GoldAccent, { x, 2.2f, bz + 3.6f }, { 26.0f, 0.5f, 0.4f }, false);
        }
        for (float wz : { z - 70.0f, z - 20.0f, z + 35.0f })
        {
            AddLandBox(StaticMatBucket::Brick,      { x + 32.0f, 7.5f, wz }, { 24.0f, 15.0f, 34.0f }, true);
            AddLandBox(StaticMatBucket::Concrete,   { x + 32.0f, 15.4f, wz }, { 25.0f, 0.8f, 35.0f }, false);
            AddLandBox(StaticMatBucket::RedAccent,  { x + 19.8f, 4.2f, wz }, { 0.5f, 1.2f, 18.0f }, false);
        }
    }

    // 5. PAYCOM CENTER (v4.5.0: Unified continuous modern arena stadium — zero disconnected blocks, zero Z-fighting!)
    {
        float x = gp.arenaCenter.x, z = gp.arenaCenter.z;
        float r = gp.arenaRadius;
        float baseY = physics::GetTerrainHeight(x, z);
        // Clean stepped concrete plaza apron
        AddLandBox(StaticMatBucket::Concrete,   { x, 0.06f, z }, { r * 2.40f, 0.12f, r * 2.40f }, false);
        AddLandBox(StaticMatBucket::ArenaStone, { x, 0.15f, z }, { r * 2.08f, 0.06f, r * 2.08f }, false);

        // Continuous 32-segment polygonal stadium shell (lower stone bowl + glass concourse + upper fascia + continuous domed roof!)
        auto addStadiumRing = [&](StaticMatBucket bucket, float rBot, float rTop, float yBot, float yTop, int segs) {
            auto& b = buckets[static_cast<int>(bucket)];
            for (int s = 0; s < segs; ++s)
            {
                float a0 = (static_cast<float>(s) / segs) * 6.2831853f;
                float a1 = (static_cast<float>(s + 1) / segs) * 6.2831853f;
                float c0 = std::cos(a0), s0 = std::sin(a0);
                float c1 = std::cos(a1), s1 = std::sin(a1);
                XMFLOAT3 p00{ x + c0 * rBot, baseY + yBot, z + s0 * rBot };
                XMFLOAT3 p10{ x + c1 * rBot, baseY + yBot, z + s1 * rBot };
                XMFLOAT3 p11{ x + c1 * rTop, baseY + yTop, z + s1 * rTop };
                XMFLOAT3 p01{ x + c0 * rTop, baseY + yTop, z + s0 * rTop };
                // Outward-facing DX11 CW winding (left-handed): (p01 - p00) x (p10 - p00) = (+Y) x (+tangent) = +radial outward!
                XMVECTOR e1 = XMVectorSubtract(XMLoadFloat3(&p01), XMLoadFloat3(&p00));
                XMVECTOR e2 = XMVectorSubtract(XMLoadFloat3(&p10), XMLoadFloat3(&p00));
                XMVECTOR n = XMVector3Normalize(XMVector3Cross(e1, e2));
                XMFLOAT3 nf; XMStoreFloat3(&nf, n);
                uint32_t vb = static_cast<uint32_t>(b.verts.size());
                float u0 = static_cast<float>(s) * 0.5f, u1 = static_cast<float>(s + 1) * 0.5f;
                PbrVertex vs[4] = {
                    { p00, nf, { u0, 1.0f }, { -s0, 0, c0, 1 } },
                    { p10, nf, { u1, 1.0f }, { -s1, 0, c1, 1 } },
                    { p11, nf, { u1, 0.0f }, { -s1, 0, c1, 1 } },
                    { p01, nf, { u0, 0.0f }, { -s0, 0, c0, 1 } },
                };
                for (int k = 0; k < 4; ++k) b.verts.push_back(vs[k]);
                b.indices.push_back(vb + 0); b.indices.push_back(vb + 3); b.indices.push_back(vb + 2);
                b.indices.push_back(vb + 0); b.indices.push_back(vb + 2); b.indices.push_back(vb + 1);
            }
        };
        const int kSegs = 32;
        const float rOuter = r + 3.2f;
        // Lower precast concrete arena bowl (0..8.5m)
        addStadiumRing(StaticMatBucket::ArenaStone, rOuter,        rOuter + 0.6f, 0.0f,  8.5f, kSegs);
        // Illuminated glass concourse band (8.5..14.0m)
        addStadiumRing(StaticMatBucket::Glass,      rOuter + 0.6f, rOuter + 0.9f, 8.5f, 14.0f, kSegs);
        // Upper dark metal fascia + gold cornice ring (14.0..18.5m)
        addStadiumRing(StaticMatBucket::LampPole,   rOuter + 0.9f, rOuter + 0.4f, 14.0f, 17.6f, kSegs);
        addStadiumRing(StaticMatBucket::GoldAccent, rOuter + 0.4f, rOuter + 0.7f, 17.6f, 18.8f, kSegs);
        // Continuous stepped modern domed roof deck (18.8m -> 25.0m -> solid cap!)
        addStadiumRing(StaticMatBucket::Concrete,   rOuter + 0.7f, rOuter * 0.68f, 18.8f, 22.8f, kSegs);
        addStadiumRing(StaticMatBucket::LampPole,   rOuter * 0.68f, rOuter * 0.28f, 22.8f, 25.0f, kSegs);
        // Solid roof center cap (outward +Y CW winding)
        {
            auto& rb = buckets[static_cast<int>(StaticMatBucket::Concrete)];
            XMFLOAT3 center{ x, baseY + 25.4f, z };
            uint32_t cIdx = static_cast<uint32_t>(rb.verts.size());
            rb.verts.push_back({ center, { 0, 1, 0 }, { 0.5f, 0.5f }, { 1, 0, 0, 1 } });
            for (int s = 0; s <= kSegs; ++s)
            {
                float a = (static_cast<float>(s % kSegs) / kSegs) * 6.2831853f;
                rb.verts.push_back({ { x + std::cos(a) * (rOuter * 0.28f), baseY + 25.0f, z + std::sin(a) * (rOuter * 0.28f) },
                    { 0, 1, 0 }, { 0.5f + std::cos(a) * 0.5f, 0.5f + std::sin(a) * 0.5f }, { 1, 0, 0, 1 } });
            }
            for (int s = 0; s < kSegs; ++s)
            {
                rb.indices.push_back(cIdx);
                rb.indices.push_back(cIdx + 1 + s + 1);
                rb.indices.push_back(cIdx + 1 + s);
            }
        }
        // Clean recessed glass entrance pavilions on North & South faces (offset cleanly outward so ZERO Z-fighting!)
        AddLandBox(StaticMatBucket::Glass,      { x, 3.6f, z - rOuter - 2.2f }, { 18.0f, 7.2f, 3.8f }, false);
        AddLandBox(StaticMatBucket::GoldAccent, { x, 7.6f, z - rOuter - 2.4f }, { 19.6f, 0.8f, 4.4f }, false);
        AddLandBox(StaticMatBucket::Glass,      { x, 3.6f, z + rOuter + 2.2f }, { 18.0f, 7.2f, 3.8f }, false);
        AddLandBox(StaticMatBucket::GoldAccent, { x, 7.6f, z + rOuter + 2.4f }, { 19.6f, 0.8f, 4.4f }, false);
        // Non-rendered interior collision AABBs strictly inside the rOuter circular stadium shell (max corner radius ~0.96*rOuter, zero protrusion!)
        {
            const float cxOff = rOuter * 0.46f;
            const float halfW = rOuter * 0.28f;
            const float halfD = rOuter * 0.62f;
            m_colliders.push_back({ { x - cxOff - halfW, baseY, z - halfD }, { x - cxOff + halfW, baseY + 18.0f, z + halfD } });
            m_colliders.push_back({ { x + cxOff - halfW, baseY, z - halfD }, { x + cxOff + halfW, baseY + 18.0f, z + halfD } });
        }
    }

    // 6. AUTOMOBILE ALLEY (10, -410)
    for (int i = -2; i <= 2; ++i)
    {
        float sx = gp.autoAlleyPos.x + i * 26.0f;
        float sz = gp.autoAlleyPos.z - 22.0f;
        AddLandBox(StaticMatBucket::Brick,      { sx, 6.0f, sz }, { 20.0f, 12.0f, 16.0f }, true);
        AddLandBox(StaticMatBucket::Glass,      { sx, 2.5f, sz + 8.1f }, { 15.0f, 4.2f, 0.25f }, false);
        AddLandBox(StaticMatBucket::RedAccent,  { sx, 6.8f, sz + 8.4f }, { 12.0f, 1.4f, 0.45f }, false);
    }

    // 7. SOUTH OKC — WD DISTRIBUTING (807 SE 83RD ST): authentic low-rise metal industrial shop + modest front parking apron
    {
        float x = gp.wdShopPos.x, z = gp.wdShopPos.z;
        // Modest, true-to-life front concrete parking apron (30m x 14m, NOT a giant empty slab!)
        AddLandBox(StaticMatBucket::Concrete,   { x, 0.05f, z - 11.0f }, { 32.0f, 0.10f, 14.0f }, false);
        for (float px = -12.0f; px <= 12.0f; px += 4.0f)
            AddLandBox(StaticMatBucket::PaintWhite, { x + px, 0.11f, z - 15.2f }, { 0.18f, 0.02f, 4.4f }, false);
        // Low-slung corrugated metal industrial shop (30m x 18m x 6.2m) with low-slope standing-seam gable roof
        AddLandBox(StaticMatBucket::MetalWarehouse, { x, 3.1f, z + 4.5f }, { 30.0f, 6.2f, 18.0f }, true);
        AddPitchedRoof(buckets, StaticMatBucket::LampPole, { x, physics::GetTerrainHeight(x, z) + 6.2f, z + 4.5f }, 30.6f, 1.9f, 18.6f, true);
        AddLandBox(StaticMatBucket::Brick,      { x, 1.15f, z - 4.62f }, { 30.2f, 2.3f, 0.30f }, false);
        AddLandBox(StaticMatBucket::RedAccent,  { x, 6.10f, z - 4.65f }, { 30.5f, 0.55f, 0.35f }, false);
        // Front office entrance glass + 2 industrial roll-up bay doors
        AddLandBox(StaticMatBucket::Glass,      { x - 9.5f, 1.55f, z - 4.70f }, { 5.4f, 2.6f, 0.22f }, false);
        for (float bx : { 1.5f, 9.5f })
        {
            AddLandBox(StaticMatBucket::PaintWhite, { x + bx, 2.15f, z - 4.70f }, { 5.2f, 4.1f, 0.22f }, false);
            AddLandBox(StaticMatBucket::LampGlow,   { x + bx, 4.65f, z - 4.78f }, { 1.1f, 0.28f, 0.28f }, false);
        }
        // Compact roadside monument sign at SE 83rd St entrance
        AddLandBox(StaticMatBucket::RedAccent,  { x - 14.5f, 1.6f, z - 16.5f }, { 4.2f, 2.2f, 0.55f }, true);
        AddLandBox(StaticMatBucket::GoldAccent, { x - 14.5f, 2.85f, z - 16.5f }, { 4.5f, 0.35f, 0.68f }, false);
        // Side yard supply crates
        AddLandBox(StaticMatBucket::Bark,       { x + 17.5f, 0.95f, z + 4.5f }, { 2.6f, 1.9f, 2.6f }, true);
    }

    AddLandSign({ gp.wdShopPos.x, 7.6f, gp.wdShopPos.z - 4.75f }, 15.0f, 2.6f, 1, 0);
    AddLandSign({ gp.wdShopPos.x - 14.5f, 1.8f, gp.wdShopPos.z - 16.9f }, 4.0f, 1.9f, 1, 0);
    AddLandSign({ gp.arenaCenter.x, 15.8f, gp.arenaCenter.z - gp.arenaRadius - 4.65f }, 18.0f, 4.2f, 1, 1);
    AddLandSign({ gp.arenaCenter.x, 15.8f, gp.arenaCenter.z + gp.arenaRadius + 4.65f }, 18.0f, 4.2f, 0, 1);
    // v4.1.0: Grounded park monument signs cleanly inside park curb (off -180 and +90 road lanes!)
    AddLandBox(StaticMatBucket::LampPole, { gp.myriadPos.x - 3.8f, 1.8f, gp.myriadPos.z + 28.0f }, { 0.28f, 3.6f, 0.28f }, false);
    AddLandBox(StaticMatBucket::LampPole, { gp.myriadPos.x + 3.8f, 1.8f, gp.myriadPos.z + 28.0f }, { 0.28f, 3.6f, 0.28f }, false);
    AddLandSign({ gp.myriadPos.x, 3.4f, gp.myriadPos.z + 28.0f }, 9.2f, 2.3f, 0, 9);
    AddLandBox(StaticMatBucket::LampPole, { gp.scissortailPos.x - 3.8f, 1.8f, gp.scissortailPos.z - 30.0f }, { 0.28f, 3.6f, 0.28f }, false);
    AddLandBox(StaticMatBucket::LampPole, { gp.scissortailPos.x + 3.8f, 1.8f, gp.scissortailPos.z - 30.0f }, { 0.28f, 3.6f, 0.28f }, false);
    AddLandSign({ gp.scissortailPos.x, 3.4f, gp.scissortailPos.z - 30.0f }, 9.2f, 2.3f, 1, 10);
    for (int i = -2; i <= 2; ++i)
        AddLandSign({ gp.autoAlleyPos.x + i * 26.0f, 6.8f, gp.autoAlleyPos.z - 13.6f }, 11.0f, 2.4f, 0, 31 + (i + 2));
    for (int bi = 0; bi < 3; ++bi)
        AddLandSign({ gp.bricktownPos.x + 19.5f, 5.2f, gp.bricktownPos.z - 70.0f + bi * 52.0f }, 12.0f, 2.6f, 3, 16 + bi);

    const int shopSignIds[4] = { 4, 5, 6, 3 };
    for (size_t si = 0; si < gp.shops.size(); ++si)
    {
        const auto& sh = gp.shops[si];
        float x = sh.worldPos.x, z = sh.worldPos.z;
        AddLandBox(StaticMatBucket::Brick,      { x, 3.8f, z - 6.5f }, { 13.5f, 7.6f, 9.5f }, true);
        AddLandBox(StaticMatBucket::Concrete,   { x, 7.85f, z - 6.5f }, { 14.2f, 0.5f, 10.2f }, false);
        AddLandBox(StaticMatBucket::Glass,      { x, 2.2f, z - 1.65f }, { 9.2f, 3.4f, 0.2f }, false);
        AddLandSign({ x, 5.5f, z - 1.45f }, 10.2f, 2.4f, 0, shopSignIds[si % 4]);
    }
    for (int i = 0; i < 2; ++i)
    {
        XMFLOAT3 qp = gp.questBoardPos[i];
        AddLandBox(StaticMatBucket::Bark,       { qp.x, 1.6f, qp.z }, { 3.0f, 2.4f, 0.4f }, true);
        AddLandSign({ qp.x, 3.2f, qp.z + 0.28f }, 3.8f, 1.25f, 0, 7);
    }
    // v3.3.0: Grounded yard sign mounted on two vertical posts resting flush at y = 0 (zero floating text!)
    {
        float sx = gp.housePlotPos.x, sz = gp.housePlotPos.z - 6.2f;
        AddLandBox(StaticMatBucket::Bark, { sx - 0.95f, 0.78f, sz }, { 0.12f, 1.56f, 0.12f }, true);
        AddLandBox(StaticMatBucket::Bark, { sx + 0.95f, 0.78f, sz }, { 0.12f, 1.56f, 0.12f }, true);
        AddLandBox(StaticMatBucket::Bark, { sx, 1.24f, sz }, { 2.25f, 0.88f, 0.10f }, false);
        AddLandSign({ sx, 1.24f, sz + 0.08f }, 2.15f, 0.82f, 0, 14);
    }

    // AUTHENTIC OKC DISTRICT COVER, HIDING PLACES & 3D GRASS TUFTS
    const XMFLOAT2 embarkStops[] = { { -164.0f, -196.0f }, { 16.0f, -164.0f }, { -344.0f, -196.0f }, { 196.0f, -164.0f }, { -164.0f, 16.0f }, { 16.0f, 196.0f } };
    for (const auto& bs : embarkStops)
    {
        AddLandBox(StaticMatBucket::Concrete, { bs.x, 0.12f, bs.y }, { 4.8f, 0.24f, 2.4f }, false);
        AddLandBox(StaticMatBucket::LampPole, { bs.x, 2.65f, bs.y }, { 4.8f, 0.18f, 2.4f }, false);
        AddLandBox(StaticMatBucket::Glass,    { bs.x, 1.35f, bs.y - 1.05f }, { 4.4f, 2.3f, 0.15f }, true);
        AddLandBox(StaticMatBucket::Bark,     { bs.x, 0.55f, bs.y - 0.55f }, { 3.2f, 0.45f, 0.55f }, true);
    }
    for (float bz = -200.0f; bz <= 40.0f; bz += 44.0f)
    {
        AddLandBox(StaticMatBucket::Brick,   { gp.bricktownPos.x - 16.5f, 0.75f, bz }, { 1.1f, 1.5f, 10.5f }, true);
        AddLandBox(StaticMatBucket::Bark,    { gp.bricktownPos.x + 21.5f, 0.85f, bz + 12.0f }, { 2.4f, 1.7f, 2.4f }, true);
        AddLandBox(StaticMatBucket::Foliage, { gp.bricktownPos.x - 20.0f, 0.90f, bz + 18.0f }, { 2.2f, 1.4f, 2.2f }, true);
    }
    for (int pi = 0; pi < 2; ++pi)
    {
        XMFLOAT3 pc = (pi == 0) ? gp.myriadPos : gp.scissortailPos;
        for (float ox : { -28.0f, 28.0f })
        {
            AddLandBox(StaticMatBucket::ArenaStone, { pc.x + ox, 0.75f, pc.z - 22.0f }, { 12.0f, 1.5f, 0.95f }, true);
            AddLandBox(StaticMatBucket::Foliage,    { pc.x + ox, 1.15f, pc.z + 22.0f }, { 9.5f, 2.1f, 2.4f }, true);
            AddLandBox(StaticMatBucket::Bark, { pc.x + ox, 3.2f, pc.z }, { 6.5f, 0.25f, 6.5f }, false);
            AddLandBox(StaticMatBucket::Bark, { pc.x + ox - 2.8f, 1.6f, pc.z - 2.8f }, { 0.35f, 3.2f, 0.35f }, true);
            AddLandBox(StaticMatBucket::Bark, { pc.x + ox + 2.8f, 1.6f, pc.z + 2.8f }, { 0.35f, 3.2f, 0.35f }, true);
        }
        for (int gi = 0; gi < 90; ++gi)
        {
            float a = static_cast<float>(gi) * 2.39996f;
            float r = 6.0f + std::sqrt(static_cast<float>(gi)) * 4.4f;
            float gx = pc.x + std::cos(a) * r, gz = pc.z + std::sin(a) * r;
            AddLandBox(StaticMatBucket::Foliage, { gx, 0.22f, gz }, { 0.38f, 0.44f, 0.14f }, false);
            AddLandBox(StaticMatBucket::Foliage, { gx, 0.22f, gz }, { 0.14f, 0.44f, 0.38f }, false);
        }
    }
    {
        float wx = gp.wdShopPos.x, wz = gp.wdShopPos.z;
        AddLandBox(StaticMatBucket::RedAccent,  { wx - 28.0f, 1.45f, wz + 14.0f }, { 2.8f, 2.9f, 7.5f }, true);
        AddLandBox(StaticMatBucket::Glass,      { wx + 30.0f, 1.45f, wz - 6.0f },  { 2.8f, 2.9f, 7.5f }, true);
        AddLandBox(StaticMatBucket::Bark,       { wx - 14.0f, 0.75f, wz - 14.0f }, { 2.6f, 1.5f, 2.6f }, true);
        AddLandBox(StaticMatBucket::GoldAccent, { wx + 18.0f, 0.95f, wz - 14.0f }, { 3.0f, 1.9f, 2.4f }, true);
        AddLandBox(StaticMatBucket::LampPole,   { wx, 1.35f, wz + 28.0f },         { 62.0f, 2.7f, 0.4f }, true);
    }

    // EXAGGERATED OVERSIZED INSTANCED PAYCOM CENTER COLISEUM (160m x 160m at ARENA_INST_X=2400)
    {
        float ax = GameplayState::ARENA_INST_X, az = GameplayState::ARENA_INST_Z, R = GameplayState::ARENA_INST_RADIUS;
        // v4.5.0: Arena grass floor top strictly at y = 0.000f (exact match to battle dino y=0.0f & GetSurfaceHeight=0.0f!)
        AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { ax, -0.31f, az }, { R * 2.35f, 0.50f, R * 2.35f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Grass,      { ax, -0.03f, az }, { R * 1.45f, 0.06f, R * 1.45f }, false);
        for (int s = 0; s < 24; ++s)
        {
            float ang = (static_cast<float>(s) / 24.0f) * 6.28318f;
            float cx = std::cos(ang), sz = std::sin(ang);
            AddBatchedBox(buckets, StaticMatBucket::Concrete,   { ax + cx * (R + 4.0f),  5.0f, az + sz * (R + 4.0f) },  { 22.0f, 10.0f, 22.0f }, false);
            AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { ax + cx * (R + 14.0f), 14.0f, az + sz * (R + 14.0f) }, { 24.0f, 18.0f, 24.0f }, false);
            AddBatchedBox(buckets, StaticMatBucket::RedAccent,  { ax + cx * (R + 22.0f), 25.0f, az + sz * (R + 22.0f) }, { 24.0f, 10.0f, 24.0f }, false);
            AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { ax + cx * (R + 22.0f), 30.8f, az + sz * (R + 22.0f) }, { 25.0f, 1.4f, 25.0f }, false);
        }
        for (int fi = 0; fi < 4; ++fi)
        {
            float a = 0.7854f + fi * 1.57079f;
            float lx = ax + std::cos(a) * (R + 16.0f), lz = az + std::sin(a) * (R + 16.0f);
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { lx, 28.0f, lz }, { 2.4f, 56.0f, 2.4f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampGlow, { lx, 56.5f, lz }, { 14.0f, 4.5f, 4.5f }, false);
            AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { ax + std::cos(a) * 38.0f, 3.5f, az + std::sin(a) * 38.0f }, { 4.2f, 7.0f, 4.2f }, false);
        }
        AddBatchedBox(buckets, StaticMatBucket::LampPole, { ax, 36.0f, az }, { 18.0f, 7.5f, 18.0f }, false);
        AddStorefrontSign(buckets, { ax, 36.0f, az + 9.3f }, 16.0f, 5.2f, 0, 1);
        AddStorefrontSign(buckets, { ax, 36.0f, az - 9.3f }, 16.0f, 5.2f, 1, 1);
        // v2.5: Clearly visible Glowing Gold/Emerald EXIT GATE ARCH on south rim of Coliseum!
        float exZ = az + R - 3.5f;
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { ax - 5.2f, 3.6f, exZ }, { 1.2f, 7.2f, 1.4f }, false);
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { ax + 5.2f, 3.6f, exZ }, { 1.2f, 7.2f, 1.4f }, false);
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { ax,        7.6f, exZ }, { 12.0f, 1.3f, 1.6f }, false);
        AddBatchedBox(buckets, StaticMatBucket::LampGlow,   { ax,        6.7f, exZ - 0.5f }, { 9.2f, 0.55f, 0.6f }, false);
    }

    // (Outer rolling terrain is seamlessly tessellated above with exact 25m shared boundary vertices!)

    // v2.5: ELEVATED I-40 CROSSTOWN EXPRESSWAY (z=+125m, 7.2m elevated concrete deck, girders, bridge piers, 4 real OKC exits & gantry signs!)
    {
        const float i40Z = 125.0f;
        for (float sx = -1040.0f; sx <= 1040.0f; sx += 80.0f)
        {
            float gy = physics::GetTerrainHeight(sx, i40Z);
            float deckY = gy + 7.2f;
            AddBatchedBox(buckets, StaticMatBucket::Asphalt,    { sx, deckY - 0.35f, i40Z },         { 80.4f, 0.70f, 26.0f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Concrete,   { sx, deckY - 1.10f, i40Z },         { 80.4f, 0.85f, 23.0f }, false);
            // v4.1.0: Camera-blocking overpass deck AABB so chase camera drops cleanly below deck underside (never clips inside!)
            m_cameraOccluders.push_back({ { sx - 40.2f, deckY - 1.58f, i40Z - 13.2f }, { sx + 40.2f, deckY + 1.10f, i40Z + 13.2f } });
            AddBatchedBox(buckets, StaticMatBucket::Concrete,   { sx, deckY + 0.55f, i40Z - 12.6f }, { 80.4f, 1.10f, 0.80f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Concrete,   { sx, deckY + 0.55f, i40Z + 12.6f }, { 80.4f, 1.10f, 0.80f }, false);
            AddBatchedBox(buckets, StaticMatBucket::PaintYellow, { sx, deckY + 0.03f, i40Z },         { 76.0f, 0.04f, 0.40f }, false);
            float px = sx + 22.0f;
            float pgy = physics::GetTerrainHeight(px, i40Z);
            AddBatchedBox(buckets, StaticMatBucket::Concrete, { px, pgy + 3.2f, i40Z - 7.5f }, { 1.8f, 6.8f, 1.8f }, true);
            AddBatchedBox(buckets, StaticMatBucket::Concrete, { px, pgy + 3.2f, i40Z + 7.5f }, { 1.8f, 6.8f, 1.8f }, true);
        }
        static const float (&kExitX)[4] = physics::kI40RampX; // v4.3.0: 1:1 OKC N-S streets (-540.6, -270.3, 0.0, 269.1)
        for (float ex : kExitX)
        {
            float gy = physics::GetTerrainHeight(ex, i40Z + 35.0f);
            for (int st = 0; st < 8; ++st)
            {
                float t = (st + 0.5f) / 8.0f;
                float rz = 180.0f - t * 44.0f;
                float ry = gy + t * 7.2f;
                AddBatchedBox(buckets, StaticMatBucket::Asphalt,  { ex + 14.0f, ry - 0.30f, rz }, { 11.0f, 0.65f, 6.2f }, false);
                AddBatchedBox(buckets, StaticMatBucket::Concrete, { ex + 14.0f, ry * 0.5f,  rz }, { 9.5f,  std::max(0.4f, ry - 0.5f), 5.0f }, false);
            }
            float gx = ex - 22.0f;
            float ggy = physics::GetTerrainHeight(gx, i40Z);
            // Steel gantry legs grounded on the elevated deck shoulders, carrying the green overhead sign.
            float deckTop = ggy + 7.2f;
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { gx, deckTop + 4.6f, i40Z - 13.5f }, { 0.55f, 9.2f, 0.55f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { gx, deckTop + 4.6f, i40Z + 13.5f }, { 0.55f, 9.2f, 0.55f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { gx, deckTop + 9.0f, i40Z },         { 0.45f, 0.45f, 27.4f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Foliage,  { gx, deckTop + 7.6f, i40Z },         { 0.40f, 3.2f, 18.0f }, false);
        }
        // ICONIC OKC SKYDANCE BRIDGE spanning over elevated I-40 at x=-120m (v4.1.0: 100% grounded piers, zero floating blocks!)
        {
            float sbx = -120.0f;
            float sgy = physics::GetTerrainHeight(sbx, i40Z);
            // Grounded concrete abutment piers from terrain up to pedestrian bridge deck (y=sgy..sgy+12.2)
            AddBatchedBox(buckets, StaticMatBucket::Concrete, { sbx, sgy + 6.1f, i40Z - 20.5f }, { 3.2f, 12.2f, 3.2f }, true);
            AddBatchedBox(buckets, StaticMatBucket::Concrete, { sbx, sgy + 6.1f, i40Z + 20.5f }, { 3.2f, 12.2f, 3.2f }, true);
            AddBatchedBox(buckets, StaticMatBucket::Concrete, { sbx, sgy + 12.2f, i40Z }, { 5.2f, 0.7f, 44.0f }, false);
            m_cameraOccluders.push_back({ { sbx - 2.8f, sgy + 11.7f, i40Z - 22.0f }, { sbx + 2.8f, sgy + 12.7f, i40Z + 22.0f } });
            // Sculpted white architectural steel arch towers anchored cleanly to the abutment piers
            AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { sbx, sgy + 18.5f, i40Z - 20.5f }, { 1.1f, 12.6f, 1.8f }, false);
            AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { sbx, sgy + 18.5f, i40Z + 20.5f }, { 1.1f, 12.6f, 1.8f }, false);
            AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { sbx, sgy + 24.5f, i40Z }, { 1.0f, 1.1f, 42.4f }, false);
        }
    }

    // v2.5: ICONIC REAL OKC LANDMARKS — Oklahoma State Capitol Dome (North), Wheeler Ferris Wheel (West) & OKC Customs Mod Garage!
    {
        float cx = 180.0f, cz = -1120.0f, cy = physics::GetTerrainHeight(cx, cz);
        AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { cx, cy + 9.0f,  cz }, { 78.0f, 18.0f, 34.0f }, true);
        AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { cx, cy + 23.0f, cz }, { 28.0f, 12.0f, 26.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Concrete,   { cx, cy + 33.0f, cz }, { 18.0f, 10.0f, 18.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { cx, cy + 41.5f, cz }, { 8.5f,  7.5f,  8.5f },  false);
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { cx, cy + 47.0f, cz }, { 1.4f,  6.0f,  1.4f },  false);
        m_buildingDoors.push_back({ "OKLAHOMA STATE CAPITOL", { cx, cy, cz + 18.0f }, { cx, cy, cz + 21.0f }, 6 });

        float wx = -860.0f, wz = 220.0f, wy = physics::GetTerrainHeight(wx, wz);
        AddBatchedBox(buckets, StaticMatBucket::LampPole,   { wx - 5.0f, wy + 12.0f, wz }, { 1.2f, 24.0f, 1.8f }, false);
        AddBatchedBox(buckets, StaticMatBucket::LampPole,   { wx + 5.0f, wy + 12.0f, wz }, { 1.2f, 24.0f, 1.8f }, false);
        for (int sp = 0; sp < 24; ++sp)
        {
            float a = sp * 0.2618f;
            float a2 = (sp + 1) * 0.2618f;
            float cy = wy + 24.0f;
            float y1 = cy + std::sin(a) * 18.0f, z1 = wz + std::cos(a) * 18.0f;
            float y2 = cy + std::sin(a2) * 18.0f, z2 = wz + std::cos(a2) * 18.0f;
            float my = (y1 + y2) * 0.5f, mz = (z1 + z2) * 0.5f;
            float seg = std::sqrt((y2-y1)*(y2-y1) + (z2-z1)*(z2-z1));
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { wx, my, mz }, { 0.7f, std::max(0.6f, std::fabs(y2-y1) + 0.5f), std::max(0.6f, std::fabs(z2-z1) + 0.5f) }, false);
            (void)seg;
            if (sp % 2 == 0)
            {
                AddBatchedBox(buckets, StaticMatBucket::LampGlow,   { wx, y1, z1 }, { 2.8f, 2.2f, 2.2f }, false);
                AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { wx, cy + std::sin(a) * 9.0f, wz + std::cos(a) * 9.0f }, { 0.55f, std::fabs(std::sin(a)) * 9.0f + 0.6f, std::fabs(std::cos(a)) * 9.0f + 0.6f }, false);
            }
        }
        AddBatchedBox(buckets, StaticMatBucket::LampPole, { wx, wy + 24.0f, wz }, { 1.6f, 2.4f, 2.4f }, false);

        float mx = 260.0f, mz = 180.0f, my = physics::GetTerrainHeight(mx, mz);
        AddBatchedBox(buckets, StaticMatBucket::Asphalt,    { mx, my + 0.04f, mz },        { 26.0f, 0.08f, 22.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Brick,      { mx, my + 3.4f,  mz - 7.5f }, { 22.0f, 6.8f,  7.0f },  true);
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { mx, my + 7.2f,  mz - 3.8f }, { 22.6f, 0.95f, 0.75f }, false);
        AddBatchedBox(buckets, StaticMatBucket::LampGlow,   { mx, my + 6.1f,  mz - 3.8f }, { 16.0f, 0.55f, 0.40f }, false);
    }

    // v2.5: 3 Real OKC Paved Car Dealership Lots (Bob Moore, Fowler CDJR, Coast to Coast)
    {
        struct DealerLot { const char* name; float x, z; };
        static const DealerLot kDealers[3] = {
            { "BOB MOORE AUTO GROUP",    90.0f, -450.0f },
            { "FOWLER CDJR (I-240)",     90.0f,  450.0f },
            { "COAST TO COAST MOTORS",  -90.0f,  450.0f }
        };
        for (const auto& dl : kDealers)
        {
            float dy = physics::GetTerrainHeight(dl.x, dl.z);
            AddBatchedBox(buckets, StaticMatBucket::Asphalt,    { dl.x, dy + 0.04f, dl.z },        { 46.0f, 0.08f, 36.0f }, false);
            for (int si = -2; si <= 2; ++si)
                AddBatchedBox(buckets, StaticMatBucket::PaintYellow, { dl.x + si * 8.0f, dy + 0.09f, dl.z + (dl.z < 0 ? 8.0f : -8.0f) }, { 0.22f, 0.03f, 6.2f }, false);
            float shZ = dl.z + (dl.z < 0 ? -10.0f : 10.0f);
            AddBatchedBox(buckets, StaticMatBucket::Concrete,   { dl.x, dy + 3.2f, shZ },          { 26.0f, 6.4f, 10.0f }, true);
            AddBatchedBox(buckets, StaticMatBucket::Glass,      { dl.x, dy + 2.4f, shZ + (dl.z < 0 ? 5.1f : -5.1f) }, { 22.0f, 4.2f, 0.30f }, false);
            AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { dl.x, dy + 6.6f, shZ + (dl.z < 0 ? 5.2f : -5.2f) }, { 26.4f, 0.65f, 0.50f }, false);
            float dFace = shZ + (dl.z < 0 ? 5.9f : -5.9f);
            float eFace = shZ + (dl.z < 0 ? 8.2f : -8.2f);
            m_buildingDoors.push_back({ dl.name, { dl.x, dy, dFace }, { dl.x, dy, eFace }, 9 });
            for (float lx : { -20.0f, 20.0f })
                for (float lz : { -15.0f, 15.0f })
                {
                    AddBatchedBox(buckets, StaticMatBucket::LampPole, { dl.x + lx, dy + 4.5f, dl.z + lz }, { 0.32f, 9.0f, 0.32f }, false);
                    AddBatchedBox(buckets, StaticMatBucket::LampGlow, { dl.x + lx, dy + 9.1f, dl.z + lz }, { 1.4f, 0.35f, 0.8f }, false);
                }
        }
    }

    // v2.5: 10 Furnished Walkable Interiors (0..4 Houses w/ Steel Home Safe + 5..9 Public OKC Buildings!)
    for (int slot = 0; slot < 10; ++slot)
    {
        const float hx = GameplayState::HOUSE_INST_X;
        const float hz = static_cast<float>(slot) * GameplayState::HOUSE_INST_Z_STEP;
        StaticMatBucket floorMat = (slot < 5) ? StaticMatBucket::Bark : (slot == 6 ? StaticMatBucket::ArenaStone : StaticMatBucket::Concrete);
        StaticMatBucket accentMat = (slot % 2 == 0) ? StaticMatBucket::Brick : StaticMatBucket::ArenaStone;
        AddBatchedBox(buckets, floorMat,                   { hx,        -0.15f, hz },        { 12.6f, 0.30f, 10.6f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Concrete,  { hx,         3.75f, hz },        { 12.6f, 0.30f, 10.6f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Concrete,  { hx,         1.80f, hz - 5.0f }, { 12.4f, 3.60f, 0.35f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Concrete,  { hx,         1.80f, hz + 5.0f }, { 12.4f, 3.60f, 0.35f }, false);
        AddBatchedBox(buckets, accentMat,                  { hx - 6.0f,  1.80f, hz },        { 0.35f, 3.60f, 10.2f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Concrete,  { hx + 6.0f,  1.80f, hz },        { 0.35f, 3.60f, 10.2f }, false);
        AddBatchedBox(buckets, StaticMatBucket::LampGlow,  { hx - 2.2f,  3.52f, hz - 1.0f }, { 2.4f, 0.14f, 0.65f }, false);
        AddBatchedBox(buckets, StaticMatBucket::LampGlow,  { hx + 2.2f,  3.52f, hz + 1.0f }, { 2.4f, 0.14f, 0.65f }, false);
        AddBatchedBox(buckets, StaticMatBucket::Bark,       { hx,         1.25f, hz + 4.78f }, { 1.55f, 2.50f, 0.16f }, false);
        AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { hx + 0.56f, 1.15f, hz + 4.66f }, { 0.16f, 0.16f, 0.16f }, false);
        if (slot < 5)
        {
            AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { hx + 1.2f,  0.02f, hz + 0.4f }, { 4.2f, 0.04f, 3.2f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Brick,      { hx + 3.6f,  0.42f, hz + 0.4f }, { 1.1f, 0.84f, 3.0f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Brick,      { hx + 4.0f,  0.92f, hz + 0.4f }, { 0.32f, 0.65f, 3.0f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Bark,       { hx + 1.4f,  0.26f, hz + 0.4f }, { 0.95f, 0.52f, 1.75f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Bark,       { hx + 3.5f,  0.28f, hz - 3.2f }, { 2.4f, 0.56f, 2.1f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Concrete,   { hx + 3.5f,  0.62f, hz - 3.2f }, { 2.2f, 0.24f, 1.9f }, false);
            AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { hx + 4.3f,  0.82f, hz - 3.2f }, { 0.55f, 0.20f, 1.6f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampPole,   { hx - 3.6f,  0.78f, hz - 4.15f }, { 1.35f, 1.56f, 1.05f }, false);
            AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { hx - 3.6f,  0.92f, hz - 3.58f }, { 0.36f, 0.36f, 0.14f }, false);
            AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { hx - 3.12f, 0.85f, hz - 3.58f }, { 0.12f, 0.48f, 0.14f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampGlow,   { hx - 3.6f,  1.66f, hz - 4.10f }, { 0.80f, 0.14f, 0.22f }, false);
        }
        else if (slot == 5)
        {
            AddBatchedBox(buckets, StaticMatBucket::Bark,       { hx,        0.52f, hz - 3.4f }, { 4.8f, 1.04f, 1.1f }, false);
            AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { hx,        1.20f, hz - 3.4f }, { 0.65f, 0.35f, 0.55f }, false);
            AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { hx - 3.6f, 0.90f, hz - 0.5f }, { 1.0f, 1.8f, 4.4f }, false);
            AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { hx + 3.6f, 0.90f, hz - 0.5f }, { 1.0f, 1.8f, 4.4f }, false);
        }
        else if (slot == 6)
        {
            AddBatchedBox(buckets, StaticMatBucket::Bark,       { hx,        0.56f, hz - 3.4f }, { 5.2f, 1.12f, 1.2f }, false);
            AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { hx - 3.8f, 1.35f, hz - 4.7f }, { 1.4f, 2.7f, 0.25f }, false);
            AddBatchedBox(buckets, StaticMatBucket::GoldAccent, { hx + 3.8f, 1.35f, hz - 4.7f }, { 1.4f, 2.7f, 0.25f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampPole,   { hx,        1.10f, hz - 3.4f }, { 0.85f, 1.2f, 0.55f }, false);
        }
        else if (slot == 7)
        {
            AddBatchedBox(buckets, StaticMatBucket::Brick,      { hx,        0.54f, hz - 3.4f }, { 5.8f, 1.08f, 1.1f }, false);
            for (float bxO : { -3.8f, 3.8f })
                for (float bzO : { -1.0f, 1.5f })
                    AddBatchedBox(buckets, StaticMatBucket::Bark, { hx + bxO, 0.44f, hz + bzO }, { 1.6f, 0.88f, 1.3f }, false);
        }
        else if (slot == 8)
        {
            AddBatchedBox(buckets, StaticMatBucket::Bark,       { hx,        0.55f, hz - 3.4f }, { 1.8f, 1.1f, 1.4f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampPole,   { hx - 4.0f, 1.40f, hz - 1.0f }, { 1.3f, 2.8f, 5.2f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampPole,   { hx + 4.0f, 1.40f, hz - 1.0f }, { 1.3f, 2.8f, 5.2f }, false);
        }
        else
        {
            AddBatchedBox(buckets, StaticMatBucket::Brick,      { hx,        0.58f, hz - 3.4f }, { 2.2f, 1.16f, 0.9f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampPole,   { hx - 4.0f, 1.10f, hz - 1.0f }, { 1.1f, 2.2f, 3.6f }, false);
            AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { hx + 3.4f, 0.14f, hz + 0.0f }, { 3.2f, 0.28f, 5.2f }, false);
        }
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
                    float bw = std::clamp(bv.Get("w").AsFloat(18.0f), 7.0f, 96.0f);
                    float bd = std::clamp(bv.Get("d").AsFloat(18.0f), 7.0f, 96.0f);
                    float bh = std::clamp(bv.Get("h").AsFloat(14.0f), 3.8f, 195.0f);
                    if (physics::Dist2D({ bx, 0, bz }, gp.arenaCenter) < gp.arenaRadius + 22.0f) continue;
                    if (physics::Dist2D({ bx, 0, bz }, gp.wdShopPos) < 34.0f) continue;
                    if (physics::Dist2D({ bx, 0, bz }, gp.devonTowerPos) < 48.0f) continue;
                    if (physics::Dist2D({ bx, 0, bz }, { 0.0f, 0.0f, -204.0f }) < 34.0f) continue;
                    // v4.3.0: Enforce citywide >= 4.5m building-to-road setback against all 1:1 uncompressed OKC streets!
                    const float (&kOkcRoads1to1)[15] = physics::kOkcRoadCoords;
                    constexpr float kMinWallFromRoadCenter = 17.5f; // 13.0m road half-width + 4.5m sidewalk/curb setback
                    bool roadIntrusion = false;
                    for (float rc : kOkcRoads1to1)
                    {
                        if ((bx - bw * 0.5f) < (rc + kMinWallFromRoadCenter) && (bx + bw * 0.5f) > (rc - kMinWallFromRoadCenter)) { roadIntrusion = true; break; }
                        if ((bz - bd * 0.5f) < (rc + kMinWallFromRoadCenter) && (bz + bd * 0.5f) > (rc - kMinWallFromRoadCenter)) { roadIntrusion = true; break; }
                    }
                    if (roadIntrusion) continue;

                    std::string matStr  = bv.Get("mat").AsString("concrete");
                    std::string roofStr = bv.Get("roof").AsString("flat");
                    std::string bName   = bv.Get("name").AsString("");
                    StaticMatBucket bMat = StaticMatBucket::Concrete;
                    if      (matStr == "brick")     bMat = StaticMatBucket::Brick;
                    else if (matStr == "glass")     bMat = StaticMatBucket::Glass;
                    else if (matStr == "metal")     bMat = StaticMatBucket::MetalWarehouse;
                    else if (matStr == "limestone") bMat = StaticMatBucket::Limestone;
                    else if (matStr == "house")     bMat = StaticMatBucket::ResidentialSiding;
                    else if (matStr == "bronze")    bMat = StaticMatBucket::DarkBronzeTower;
                    bool isHouse = (matStr == "house" || roofStr == "pitched");
                    bool isMetalWh = (matStr == "metal" || roofStr == "gabled_low");
                    float by = physics::GetTerrainHeight(bx, bz);
                    int bId = okcBldSerial++;
                    uint8_t mk = (matStr == "brick") ? 1 : (matStr == "glass" ? 2 : 0);
                    DestructibleBuilding* dbPtr = nullptr;
                    if (populateDestructibles)
                    {
                        DestructibleBuilding db;
                        db.id = bId;
                        db.center = { bx, by, bz };
                        db.width = bw; db.height = bh; db.depth = bd;
                        db.matKind = mk;
                        float vol = bw * bd * bh;
                        if (vol < 26000.0f)
                        {
                            float t = std::clamp((vol - 13000.0f) / 13000.0f, 0.0f, 1.0f);
                            db.maxHp = std::clamp(1600.0f + t * 1200.0f, 1600.0f, 2800.0f);
                            db.rebuildDaysTotal = 2.5f;
                        }
                        else if (vol < 52000.0f)
                        {
                            float t = std::clamp((vol - 26000.0f) / 26000.0f, 0.0f, 1.0f);
                            db.maxHp = std::clamp(3800.0f + t * 7200.0f, 3800.0f, 11000.0f);
                            db.rebuildDaysTotal = 4.5f;
                        }
                        else
                        {
                            float t = std::clamp((vol - 52000.0f) / 240000.0f, 0.0f, 1.0f);
                            db.maxHp = std::clamp(12000.0f + std::pow(t, 0.78f) * 26000.0f, 12000.0f, 38000.0f);
                            db.rebuildDaysTotal = 6.5f;
                        }
                        db.hp = db.maxHp;
                        for (const auto& saved : gp.pendingLoadedBuildings)
                        {
                            if (saved.id == bId)
                            {
                                db.hp = std::clamp(saved.hp, 0.0f, db.maxHp);
                                db.damageStage = std::clamp(saved.damageStage, 0, 4);
                                db.collapsed = saved.collapsed || saved.collapsing;
                                db.collapsing = false;
                                db.collapseProgress = db.collapsed ? 1.0f : 0.0f;
                                if (saved.rebuildDaysTotal > 0.5f) db.rebuildDaysTotal = saved.rebuildDaysTotal;
                                db.rebuildDaysDone = std::clamp(saved.rebuildDaysDone, 0.0f, db.rebuildDaysTotal);
                                break;
                            }
                        }
                        db.colliderIdx = static_cast<int>(m_colliders.size());
                        gp.destructibleBuildings.push_back(db);
                        dbPtr = &gp.destructibleBuildings.back();
                    }
                    else if (bId < static_cast<int>(gp.destructibleBuildings.size()))
                    {
                        dbPtr = &gp.destructibleBuildings[bId];
                        dbPtr->colliderIdx = static_cast<int>(m_colliders.size());
                    }
                    if (dbPtr && (dbPtr->collapsing || dbPtr->collapsed || dbPtr->warningTimer > 0.0f))
                    {
                        // Collapsed / under construction: add low climbable rubble collider instead of tall standing tower!
                        AABB rBox;
                        rBox.minPt = { bx - bw * 0.45f, by - 1.0f, bz - bd * 0.45f };
                        rBox.maxPt = { bx + bw * 0.45f, by + 2.0f, bz + bd * 0.45f };
                        m_colliders.push_back(rBox);
                        continue;
                    }
                    auto AddBldBox = [&](StaticMatBucket b, XMFLOAT3 c, XMFLOAT3 s, bool col) { AddBatchedBox(buckets, b, { c.x, c.y + by, c.z }, s, col); };
                    auto AddBldSign = [&](XMFLOAT3 c, float w, float h, int dir, int idx) { AddStorefrontSign(buckets, { c.x, c.y + by, c.z }, w, h, dir, idx); };
                    // Deep 6m concrete foundation skirt so buildings on slopes NEVER have floating corners!
                    AddBatchedBox(buckets, StaticMatBucket::Concrete, { bx, by - 3.0f, bz }, { bw + 0.25f, 6.0f, bd + 0.25f }, false);
                    AddBldBox(bMat, { bx, bh * 0.5f, bz }, { bw, bh, bd }, true);
                    if (isHouse)
                    {
                        // Authentic Oklahoma single-story residential pitched gable roof + front porch window/door
                        AddPitchedRoof(buckets, StaticMatBucket::Bark, { bx, by + bh, bz }, bw + 0.9f, std::clamp(std::min(bw, bd) * 0.24f, 1.6f, 3.0f), bd + 0.9f, bw >= bd);
                        float fZ = bz + bd * 0.5f;
                        AddBldBox(StaticMatBucket::Glass, { bx - bw * 0.24f, 1.55f, fZ + 0.06f }, { bw * 0.22f, 1.4f, 0.14f }, false);
                        AddBldBox(StaticMatBucket::Bark,  { bx + bw * 0.18f, 1.15f, fZ + 0.06f }, { 1.15f, 2.2f, 0.14f }, false);
                    }
                    else if (isMetalWh)
                    {
                        // South OKC low-slung corrugated metal industrial warehouse with low-slope standing-seam roof & roll-up bay door
                        AddPitchedRoof(buckets, StaticMatBucket::LampPole, { bx, by + bh, bz }, bw + 0.5f, 1.5f, bd + 0.5f, bw >= bd);
                        float fZ = bz + bd * 0.5f;
                        AddBldBox(StaticMatBucket::PaintWhite, { bx, 2.05f, fZ + 0.08f }, { std::min(5.2f, bw * 0.36f), 3.9f, 0.18f }, false);
                    }
                    else
                    {
                        // Downtown / Bricktown flat tar roof + parapet + stone coping + rooftop HVAC
                        AddBldBox(StaticMatBucket::Asphalt,  { bx, bh + 0.15f, bz }, { bw - 1.0f, 0.30f, bd - 1.0f }, false);
                        AddBldBox(StaticMatBucket::Concrete, { bx, bh + 0.65f, bz + bd * 0.5f - 0.35f }, { bw + 0.5f, 1.3f, 0.7f }, false);
                        AddBldBox(StaticMatBucket::Concrete, { bx, bh + 0.65f, bz - bd * 0.5f + 0.35f }, { bw + 0.5f, 1.3f, 0.7f }, false);
                        AddBldBox(StaticMatBucket::Concrete, { bx + bw * 0.5f - 0.35f, bh + 0.65f, bz }, { 0.7f, 1.3f, bd }, false);
                        AddBldBox(StaticMatBucket::Concrete, { bx - bw * 0.5f + 0.35f, bh + 0.65f, bz }, { 0.7f, 1.3f, bd }, false);
                        AddBldBox(StaticMatBucket::ArenaStone, { bx, bh + 1.36f, bz + bd * 0.5f - 0.35f }, { bw + 0.7f, 0.18f, 0.88f }, false);
                        AddBldBox(StaticMatBucket::ArenaStone, { bx, bh + 1.36f, bz - bd * 0.5f + 0.35f }, { bw + 0.7f, 0.18f, 0.88f }, false);
                        m_worldProps.push_back({ { bx - bw * 0.24f, by + bh + 0.30f, bz + bd * 0.20f }, 0.0f, 1.8f, WorldPropKind::Hvac });
                        if (bw >= 18.0f && bd >= 18.0f)
                            m_worldProps.push_back({ { bx + bw * 0.22f, by + bh + 0.30f, bz - bd * 0.22f }, 1.5708f, 1.6f, WorldPropKind::Hvac });
                        if (bh >= 14.0f)
                        {
                            for (float fy = 4.2f; fy < bh - 2.0f; fy += (bh > 40.0f ? 9.6f : 6.4f))
                                AddBldBox(StaticMatBucket::ArenaStone, { bx, fy, bz }, { bw + 0.42f, 0.34f, bd + 0.42f }, false);
                        }
                        if (bw >= 12.0f)
                        {
                            float fZ = bz + bd * 0.5f;
                            AddBldBox(StaticMatBucket::Glass,      { bx - bw * 0.28f, 1.85f, fZ + 0.08f }, { bw * 0.32f, 2.9f, 0.18f }, false);
                            AddBldBox(StaticMatBucket::Glass,      { bx + bw * 0.28f, 1.85f, fZ + 0.08f }, { bw * 0.32f, 2.9f, 0.18f }, false);
                            AddBldBox(StaticMatBucket::LampPole,   { bx, 3.45f, fZ + 0.18f }, { bw * 0.94f, 0.22f, 0.36f }, false);
                            if (matStr == "brick")
                            {
                                AddBldBox(StaticMatBucket::RedAccent, { bx - bw * 0.28f, 3.55f, fZ + 0.72f }, { bw * 0.34f, 0.16f, 1.25f }, false);
                                AddBldBox(StaticMatBucket::RedAccent, { bx + bw * 0.28f, 3.55f, fZ + 0.72f }, { bw * 0.34f, 0.16f, 1.25f }, false);
                            }
                        }
                    }
                    if (bh >= 38.0f && bw >= 18.0f && bd >= 18.0f)
                    {
                        // Painted concrete Helipad with bold yellow 'H' on tall OKC towers!
                        AddBldBox(StaticMatBucket::Concrete,   { bx,        bh + 0.36f, bz }, { 10.5f, 0.18f, 10.5f }, false);
                        AddBldBox(StaticMatBucket::GoldAccent, { bx - 2.0f, bh + 0.48f, bz }, { 0.85f, 0.06f, 5.4f }, false);
                        AddBldBox(StaticMatBucket::GoldAccent, { bx + 2.0f, bh + 0.48f, bz }, { 0.85f, 0.06f, 5.4f }, false);
                        AddBldBox(StaticMatBucket::GoldAccent, { bx,        bh + 0.48f, bz }, { 4.0f,  0.06f, 0.85f }, false);
                        // Offset elevator penthouse beside the helipad
                        AddBldBox(StaticMatBucket::ArenaStone, { bx + bw * 0.28f, bh + 1.85f, bz + bd * 0.26f }, { bw * 0.22f, 3.1f, bd * 0.22f }, false);
                    }
                    else if (bh >= 16.0f)
                    {
                        // Elevator penthouse + roof access door on mid-rise buildings
                        AddBldBox(StaticMatBucket::ArenaStone, { bx, bh + 1.8f, bz }, { bw * 0.28f, 2.8f, bd * 0.28f }, false);
                        AddBldBox(StaticMatBucket::LampPole,   { bx, bh + 1.3f, bz + bd * 0.14f + 0.06f }, { 1.1f, 2.1f, 0.12f }, false);
                    }
                    if (bh >= 45.0f)
                        AddBldBox(StaticMatBucket::LampPole, { bx + bw * 0.12f, bh + 8.5f, bz }, { 0.28f, 12.0f, 0.28f }, false);
                    int eraH = static_cast<int>(std::fabs(bx * 7.0f + bz * 13.0f)) % 5;
                    if (eraH == 0 && bh >= 22.0f)
                        AddBldBox(StaticMatBucket::ArenaStone, { bx, bh + 4.5f, bz }, { bw * 0.62f, 9.0f, bd * 0.62f }, false);
                    else if (eraH == 1 && bh >= 14.0f)
                        AddBldBox(StaticMatBucket::Brick, { bx, bh + 2.1f, bz + bd * 0.5f - 0.5f }, { bw * 0.55f, 3.2f, 1.0f }, false);
                    else if (eraH == 2)
                        AddBldBox(StaticMatBucket::Concrete, { bx, 3.6f, bz + bd * 0.5f + 1.2f }, { bw * 0.72f, 0.45f, 2.4f }, false);
                    {
                        float dZ = bz + bd * 0.5f;
                        float backZ = bz - bd * 0.5f;
                        AddBldBox(StaticMatBucket::Glass,      { bx, 1.35f, dZ + 0.12f }, { 2.1f, 2.7f, 0.26f }, false);
                        AddBldBox(StaticMatBucket::GoldAccent, { bx, 2.85f, dZ + 0.55f }, { 2.8f, 0.28f, 1.1f }, false);
                        int tmpl = (bh >= 28.0f) ? 6 : (bMat == StaticMatBucket::Brick ? 7 : ((eraH == 0) ? 5 : ((eraH == 3) ? 8 : 9)));
                        static const char* kBldNames[5] = { "OKC RETAIL SHOP", "OKC OFFICE TOWER", "OKC DINER & CAFE", "OKC INDUSTRIAL WAREHOUSE", "OKC AUTO GARAGE" };
                        m_buildingDoors.push_back({ kBldNames[tmpl - 5], { bx, by, dZ + 1.0f }, { bx, by, dZ + 3.2f }, tmpl });
                        // v3.0: Real Poly Haven CC0 3D-Scanned Street & Sidewalk Props (bench, trees/bushes, streetlamp, fire hydrant, trashcan)
                        float benchX = bx - bw * 0.34f;
                        m_worldProps.push_back({ { benchX, by, dZ + 2.3f }, 0.0f, 1.0f, WorldPropKind::Bench });
                        float plX = bx + bw * 0.34f;
                        if ((bId % 3) == 0)
                            m_worldProps.push_back({ { plX, by, dZ + 2.5f }, static_cast<float>(bId) * 0.7f, 0.82f, WorldPropKind::TreeOak });
                        else
                            m_worldProps.push_back({ { plX, by, dZ + 2.3f }, static_cast<float>(bId) * 1.1f, 1.05f, WorldPropKind::Bush });
                        if ((bId % 2) == 0)
                            m_worldProps.push_back({ { bx + bw * 0.46f, by, dZ + 3.1f }, 0.0f, 1.0f, WorldPropKind::Hydrant });
                        else
                            m_worldProps.push_back({ { bx - bw * 0.46f, by, dZ + 3.0f }, 0.4f, 1.0f, WorldPropKind::Trashcan });
                        if ((bId % 2) == 0)
                            m_worldProps.push_back({ { bx - bw * 0.48f, by, dZ + 3.2f }, 0.0f, 1.0f, WorldPropKind::StreetLamp });
                        // v3.2.0: Dense real CC0 sidewalk dressing (brick paver apron, overhead utility lines, striped awnings, planter boxes, potted plants, cafe sets)
                        if (bw >= 10.0f)
                        {
                            AddBldBox(StaticMatBucket::BrickPaver, { bx, 0.004f, dZ + 2.15f }, { bw + 1.2f, 0.008f, 4.1f }, false);
                            if ((bId % 2) == 0)
                            {
                                AddBldBox(StaticMatBucket::LampPole, { bx, 7.35f, dZ + 3.2f }, { bw + 4.0f, 0.035f, 0.035f }, false);
                                AddBldBox(StaticMatBucket::LampPole, { bx, 7.65f, dZ + 3.2f }, { bw + 4.0f, 0.035f, 0.035f }, false);
                            }
                            StaticMatBucket awnMat = ((bId % 3) == 0) ? StaticMatBucket::RedAccent : (((bId % 3) == 1) ? StaticMatBucket::ArenaStone : StaticMatBucket::GoldAccent);
                            AddBldBox(awnMat, { bx, 3.08f, dZ + 0.85f }, { std::min(bw * 0.62f, 8.4f), 0.14f, 1.65f }, false);
                            AddBldBox(StaticMatBucket::LampPole, { bx - std::min(bw * 0.30f, 4.0f), 2.95f, dZ + 1.55f }, { 0.06f, 0.32f, 0.06f }, false);
                            AddBldBox(StaticMatBucket::LampPole, { bx + std::min(bw * 0.30f, 4.0f), 2.95f, dZ + 1.55f }, { 0.06f, 0.32f, 0.06f }, false);
                            m_worldProps.push_back({ { bx - 1.85f, by, dZ + 0.95f }, 0.3f * bId, 0.95f, WorldPropKind::PottedPlant });
                            m_worldProps.push_back({ { bx + 1.85f, by, dZ + 0.95f }, 1.1f * bId, 0.95f, WorldPropKind::PottedPlant });
                            if ((bId % 3) == 1 && bw >= 14.0f)
                                m_worldProps.push_back({ { bx + bw * 0.22f, by, dZ + 2.35f }, 0.0f, 0.92f, WorldPropKind::CafeSet });
                            else
                                m_worldProps.push_back({ { bx - bw * 0.18f, by, dZ + 2.20f }, 0.0f, 0.95f, WorldPropKind::PlanterBox });
                        }
                        // v3.0: Detailed Multi-Part Back-Alley Clutter (weathered steel dumpster with black hinged lids, slatted wooden pallets, conduit pipes, AC condensers, iron fire escape!)
                        float dmpX = bx - bw * 0.28f;
                        AddBldBox(StaticMatBucket::LampPole,   { dmpX, 0.62f, backZ - 1.35f }, { 2.15f, 1.15f, 1.45f }, false); // dark steel dumpster body
                        AddBldBox(StaticMatBucket::Asphalt,    { dmpX - 0.52f, 1.25f, backZ - 1.35f }, { 1.02f, 0.12f, 1.50f }, false); // black hinged lid L
                        AddBldBox(StaticMatBucket::Asphalt,    { dmpX + 0.52f, 1.28f, backZ - 1.35f }, { 1.02f, 0.12f, 1.50f }, false); // black hinged lid R
                        AddBldBox(StaticMatBucket::Concrete,   { dmpX, 0.62f, backZ - 1.35f }, { 2.28f, 0.16f, 0.24f }, false); // side fork lift pockets
                        // Slatted wooden pallets + stacked supply crates
                        float palX = bx + bw * 0.24f;
                        AddBldBox(StaticMatBucket::Bark,       { palX, 0.08f, backZ - 1.15f }, { 1.35f, 0.14f, 1.20f }, false);
                        AddBldBox(StaticMatBucket::Bark,       { palX, 0.24f, backZ - 1.15f }, { 1.35f, 0.14f, 1.20f }, false);
                        AddBldBox(StaticMatBucket::ArenaStone, { palX - 0.18f, 0.62f, backZ - 1.18f }, { 0.72f, 0.62f, 0.68f }, false);
                        // Wall-mounted AC condenser + vertical galvanized conduit pipe + safety bollards
                        AddBldBox(StaticMatBucket::Concrete,   { bx + bw * 0.38f, 0.52f, backZ - 0.75f }, { 0.92f, 0.88f, 0.68f }, false);
                        AddBldBox(StaticMatBucket::LampPole,   { bx + bw * 0.38f, 0.52f, backZ - 1.11f }, { 0.62f, 0.62f, 0.06f }, false); // fan grille
                        AddBldBox(StaticMatBucket::LampPole,   { bx + bw * 0.44f, bh * 0.45f, backZ - 0.12f }, { 0.14f, bh * 0.85f, 0.14f }, false); // conduit pipe
                        AddBldBox(StaticMatBucket::GoldAccent, { bx - bw * 0.44f, 0.52f, backZ - 1.95f }, { 0.18f, 1.04f, 0.18f }, false);
                        // Bricktown iron fire escape balcony on multi-story brick buildings!
                        if (matStr == "brick" && bh >= 10.5f)
                        {
                            AddBldBox(StaticMatBucket::LampPole, { bx, 5.2f, backZ - 0.65f }, { bw * 0.42f, 0.12f, 1.15f }, false);
                            AddBldBox(StaticMatBucket::LampPole, { bx, 6.1f, backZ - 1.20f }, { bw * 0.42f, 0.08f, 0.08f }, false);
                            AddBldBox(StaticMatBucket::LampPole, { bx - bw * 0.20f, 5.7f, backZ - 1.20f }, { 0.08f, 0.95f, 0.08f }, false);
                            AddBldBox(StaticMatBucket::LampPole, { bx + bw * 0.20f, 5.7f, backZ - 1.20f }, { 0.08f, 0.95f, 0.08f }, false);
                        }
                    }
                    // Break up cube silhouettes: pitched shingled roofs on low-rise buildings, stepped setbacks & water towers on mid/high-rise!
                    if (bh < 15.5f && bw < 28.0f && bd < 28.0f)
                    {
                        AddPitchedRoof(buckets, (matStr == "brick") ? StaticMatBucket::Asphalt : StaticMatBucket::Concrete,
                            { bx, by + bh + 0.15f, bz }, bw + 0.7f, std::clamp(std::min(bw, bd) * 0.22f, 1.8f, 4.2f), bd + 0.7f, bw >= bd);
                    }
                    else if (eraH == 3 && bh >= 18.0f)
                    {
                        // Classic OKC rooftop water tower on steel stilts!
                        float wtx = bx - bw * 0.24f, wtz = bz - bd * 0.22f;
                        AddBldBox(StaticMatBucket::LampPole, { wtx - 0.8f, bh + 1.4f, wtz - 0.8f }, { 0.18f, 2.8f, 0.18f }, false);
                        AddBldBox(StaticMatBucket::LampPole, { wtx + 0.8f, bh + 1.4f, wtz - 0.8f }, { 0.18f, 2.8f, 0.18f }, false);
                        AddBldBox(StaticMatBucket::LampPole, { wtx - 0.8f, bh + 1.4f, wtz + 0.8f }, { 0.18f, 2.8f, 0.18f }, false);
                        AddBldBox(StaticMatBucket::LampPole, { wtx + 0.8f, bh + 1.4f, wtz + 0.8f }, { 0.18f, 2.8f, 0.18f }, false);
                        AddBldBox(StaticMatBucket::Bark,     { wtx, bh + 4.1f, wtz }, { 2.5f, 2.8f, 2.5f }, false);
                        AddPitchedRoof(buckets, StaticMatBucket::LampPole, { wtx, by + bh + 5.5f, wtz }, 2.9f, 1.2f, 2.9f, true);
                    }
                    if (matStr == "brick")
                        AddBldBox(StaticMatBucket::RedAccent, { bx, 3.65f, bz + bd * 0.5f + 0.52f }, { bw * 0.62f, 0.28f, 0.95f }, false);

                    int signIdx = -1;
                    if (!bName.empty())
                    {
                        if (bName.find("Colcord") != std::string::npos) signIdx = 27;
                        else if (bName.find("Wyndham") != std::string::npos) signIdx = 28;
                        else if (bName.find("Holiday Inn") != std::string::npos) signIdx = 29;
                        else if (bName.find("Robinson") != std::string::npos) signIdx = 30;
                        else if (bName.find("Hooters") != std::string::npos) signIdx = 23;
                        else if (bName.find("Peachwave") != std::string::npos) signIdx = 26;
                        else if (bName.find("Abuelo") != std::string::npos) signIdx = 20;
                        else if (bName.find("Hudson") != std::string::npos) signIdx = 21;
                        else if (bName.find("Whiskey") != std::string::npos) signIdx = 22;
                        else if (bName.find("Joinery") != std::string::npos) signIdx = 24;
                        else if (bName.find("Exhibit") != std::string::npos) signIdx = 25;
                        else if (bName.find("Park House") != std::string::npos) signIdx = 42;
                        else if (bName.find("Devon") != std::string::npos) signIdx = 43;
                        else if (bName.find("Sunset") != std::string::npos) signIdx = 44;
                        else if (bName.find("Miller") != std::string::npos) signIdx = 45;
                        else if (bName.find("Parking") != std::string::npos) signIdx = 46;
                        else signIdx = 47;
                    }
                    else if ((static_cast<int>(std::fabs(bx + bz)) % 3) == 0)
                    {
                        signIdx = 16 + (static_cast<int>(std::fabs(bx * 3.0f + bz * 5.0f)) % 32);
                    }
                    if (signIdx >= 0)
                        AddBldSign({ bx, 5.45f, bz + bd * 0.5f + 0.44f }, std::clamp(bw * 0.55f, 5.5f, 13.0f), 2.2f, 0, signIdx);
                    if ((static_cast<int>(std::fabs(bx)) % 4) == 0)
                    {
                        AddBldBox(StaticMatBucket::LampPole, { bx + bw * 0.5f + 1.4f, 0.62f, bz - bd * 0.3f }, { 1.55f, 1.15f, 2.10f }, true);
                        AddBldBox(StaticMatBucket::Asphalt,  { bx + bw * 0.5f + 1.4f, 1.24f, bz - bd * 0.3f }, { 1.60f, 0.12f, 2.15f }, false);
                        AddBldBox(StaticMatBucket::Concrete, { bx - bw * 0.5f - 1.1f, 0.78f, bz + bd * 0.3f }, { 1.10f, 1.50f, 0.95f }, true);
                    }
                }
            }
        }
    }

    // v3.0: Slender Realistic OKC Cobra-Head Streetlamps (dark galvanized pole + outreach arm + compact LED luminaire)
    for (float p = -540.0f; p <= 540.0f; p += 60.0f)
    {
        // v4.3.0 fix: lamps line the 1:1 downtown roads, pole on the sidewalk (15.6m from centerline, road half-width 13m)
        for (float av : { physics::kOkcRoadCoords[6], physics::kOkcRoadCoords[7], physics::kOkcRoadCoords[8] })
        {
            float ly = physics::GetTerrainHeight(p, av + 15.6f);
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { p, ly + 3.6f, av + 15.6f }, { 0.16f, 7.2f, 0.16f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { p, ly + 7.15f, av + 14.7f }, { 0.10f, 0.10f, 1.85f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { p, ly + 7.18f, av + 13.75f }, { 0.36f, 0.11f, 0.52f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampGlow, { p, ly + 7.10f, av + 13.75f }, { 0.26f, 0.05f, 0.38f }, false);
        }
    }


    // v4.3.0: Terrain-conforming 1:1 uncompressed OKC roads, raised curbs & sidewalks!
    // Every vertex samples physics::GetTerrainHeight(x, z) + offset so ZERO roads float above valleys,
    // ZERO cars vanish under roads, and ZERO grass/dirt bleeds through city streets!
    {
        const float roads[] = { -982.2f,-810.8f,-675.6f,-540.6f,-406.5f,-270.3f,-136.2f,0.0f,134.1f,269.1f,404.3f,539.4f,673.5f,809.7f,980.0f };
        const int nRoads = 15;
        auto addTerrainRibbon = [&](StaticMatBucket mat, bool alongZ, float fixedCoord, float width, float yOffset, float minSpan, float maxSpan, float step) {
            auto& b = buckets[static_cast<int>(mat)];
            float hw = width * 0.5f;
            float uvTile = 1.0f / 8.0f;
            for (float s = minSpan; s < maxSpan - 0.5f; s += step)
            {
                float s1 = std::min(s + step, maxSpan);
                float x0L = alongZ ? (fixedCoord - hw) : s;
                float x0R = alongZ ? (fixedCoord + hw) : s;
                float z0L = alongZ ? s : (fixedCoord - hw);
                float z0R = alongZ ? s : (fixedCoord + hw);
                float x1L = alongZ ? (fixedCoord - hw) : s1;
                float x1R = alongZ ? (fixedCoord + hw) : s1;
                float z1L = alongZ ? s1 : (fixedCoord - hw);
                float z1R = alongZ ? s1 : (fixedCoord + hw);
                // v4.4.0: Exact single-source-of-truth terrain height at every road/sidewalk vertex
                // so visual road surface == physics::GetSurfaceHeight(x, z, y) everywhere (ZERO sunken tires on hills!)
                float y0L = physics::GetTerrainHeight(x0L, z0L) + yOffset;
                float y0R = physics::GetTerrainHeight(x0R, z0R) + yOffset;
                float y1L = physics::GetTerrainHeight(x1L, z1L) + yOffset;
                float y1R = physics::GetTerrainHeight(x1R, z1R) + yOffset;
                uint32_t base = static_cast<uint32_t>(b.verts.size());
                XMFLOAT3 pts[4] = { { x0L, y0L, z0L }, { x0R, y0R, z0R }, { x1R, y1R, z1R }, { x1L, y1L, z1L } };
                XMFLOAT2 uvs[4] = { { 0.0f, s * uvTile }, { width * uvTile, s * uvTile }, { width * uvTile, s1 * uvTile }, { 0.0f, s1 * uvTile } };
                for (int k = 0; k < 4; ++k)
                {
                    PbrVertex v = {};
                    v.pos = pts[k]; v.normal = { 0.0f, 1.0f, 0.0f }; v.uv = uvs[k]; v.tangent = { 1.0f, 0.0f, 0.0f, 1.0f };
                    b.verts.push_back(v);
                }
                b.indices.push_back(base + 0); b.indices.push_back(base + 2); b.indices.push_back(base + 1);
                b.indices.push_back(base + 0); b.indices.push_back(base + 3); b.indices.push_back(base + 2);
            }
        };
        for (int i = 0; i < nRoads; ++i)
        {
            float a = roads[i];
            addTerrainRibbon(StaticMatBucket::Asphalt, true,  a, 26.0f, physics::kRoadSurfaceLift - 0.004f, -1120.0f, 1120.0f, 10.0f);
            addTerrainRibbon(StaticMatBucket::Asphalt, false, a, 26.0f, physics::kRoadSurfaceLift + 0.004f, -1120.0f, 1120.0f, 10.0f);
            for (float side : { -1.0f, 1.0f })
            {
                addTerrainRibbon(StaticMatBucket::Concrete,   true,  a + side * 15.6f, 5.2f,  physics::kSidewalkSurfaceLift - 0.003f, -1120.0f, 1120.0f, 20.0f);
                addTerrainRibbon(StaticMatBucket::Concrete,   false, a + side * 15.6f, 5.2f,  physics::kSidewalkSurfaceLift + 0.003f, -1120.0f, 1120.0f, 20.0f);
                addTerrainRibbon(StaticMatBucket::ArenaStone, true,  a + side * 13.15f, 0.35f, physics::kCurbSurfaceLift - 0.002f,    -1120.0f, 1120.0f, 20.0f);
                addTerrainRibbon(StaticMatBucket::ArenaStone, false, a + side * 13.15f, 0.35f, physics::kCurbSurfaceLift + 0.002f,    -1120.0f, 1120.0f, 20.0f);
            }
        }
        // Painted road labels, UVs oriented so text reads forward.
        auto addRoadLabel = [&](float x, float z, float yaw, int row) {
            auto& b = buckets[static_cast<int>(StaticMatBucket::RoadLabel)];
            uint32_t base = static_cast<uint32_t>(b.verts.size());
            float hw = 5.4f, hd = 1.5f;
            float c = std::cos(yaw), sn = std::sin(yaw);
            float y = physics::GetTerrainHeight(x, z) + 0.08f;
            XMFLOAT3 corners[4] = {
                { x + (-hw) * c - (-hd) * sn, y, z + (-hw) * sn + (-hd) * c },
                { x + ( hw) * c - (-hd) * sn, y, z + ( hw) * sn + (-hd) * c },
                { x + ( hw) * c - ( hd) * sn, y, z + ( hw) * sn + ( hd) * c },
                { x + (-hw) * c - ( hd) * sn, y, z + (-hw) * sn + ( hd) * c },
            };
            float v0 = row / 5.0f, v1 = (row + 1) / 5.0f;
            XMFLOAT2 uvs[4] = { {0.02f, v0 + 0.01f}, {0.98f, v0 + 0.01f}, {0.98f, v1 - 0.01f}, {0.02f, v1 - 0.01f} };
            for (int k = 0; k < 4; ++k)
            {
                PbrVertex v = {};
                v.pos = corners[k]; v.normal = {0,1,0}; v.uv = uvs[k]; v.tangent = {1,0,0,1};
                b.verts.push_back(v);
            }
            b.indices.push_back(base+0); b.indices.push_back(base+2); b.indices.push_back(base+1);
            b.indices.push_back(base+0); b.indices.push_back(base+3); b.indices.push_back(base+2);
        };
        // v4.3.0 fix: painted labels centered on the 1:1 road centerlines (physics::kOkcRoadCoords)
        addRoadLabel(physics::kOkcRoadCoords[6], 40.0f, 0.0f, 0);    // OMAHA (x=-136.2)
        addRoadLabel(physics::kOkcRoadCoords[5], -40.0f, 0.0f, 1);   // NEBRASKA (x=-270.3)
        addRoadLabel(30.0f, physics::kOkcRoadCoords[9], 1.5708f, 2); // OKLAHOMA RIVER BLVD (z=269.1)
        addRoadLabel(40.0f, 0.0f, 1.5708f, 3);
        addRoadLabel(-40.0f, physics::kOkcRoadCoords[8], 1.5708f, 4); // z=134.1

        // v3.5.0: Authentic Street-Level Oklahoma City Interstate Shields (I-35, I-40, I-240, US-77),
        // Green OKC Street-Name Signs on weathered galvanized posts, and Oklahoma red-clay soil shoulders.
        // v4.2.0: explicit atlas UVs (2048x1536) for corrected mixed-case OKC blades, Oklahoma shields, guide sign.
        auto addOkcSignPost = [&](float x, float z, float yaw, float u0, float v0, float u1, float v1, float signW, float signH, float postH) {
            float gy = physics::GetTerrainHeight(x, z);
            // Weathered galvanized steel signpost (mounted strictly on sidewalk curb, never in road lanes)
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { x, gy + postH * 0.5f, z }, { 0.11f, postH, 0.11f }, false);
            auto& b = buckets[static_cast<int>(StaticMatBucket::OkcSign)];
            float hw = signW * 0.5f, hh = signH * 0.5f;
            float sy = gy + postH - hh * 0.35f;
            float c = std::cos(yaw), sn = std::sin(yaw);
            // Front & back faces so signs read clearly from both directions
            for (int side = 0; side < 2; ++side)
            {
                float nz = (side == 0) ? 0.07f : -0.07f;
                float sgn = (side == 0) ? 1.0f : -1.0f;
                uint32_t base = static_cast<uint32_t>(b.verts.size());
                // v4.4.0 Blocker 2 fix: CW winding for D3D11_CULL_BACK (FrontCounterClockwise=FALSE)
                // and outward-facing left-to-right UVs on BOTH front (side=0) and back (side=1) faces.
                XMFLOAT3 local[4] = {
                    {  hw * sgn,  hh, nz }, { -hw * sgn,  hh, nz },
                    { -hw * sgn, -hh, nz }, {  hw * sgn, -hh, nz }
                };
                XMFLOAT2 uvs[4] = { {u0, v0}, {u1, v0}, {u1, v1}, {u0, v1} };
                XMFLOAT3 wn = { -sn * sgn, 0.0f, c * sgn };
                for (int k = 0; k < 4; ++k)
                {
                    PbrVertex v = {};
                    v.pos = { x + local[k].x * c - local[k].z * sn, sy + local[k].y, z + local[k].x * sn + local[k].z * c };
                    v.normal = wn; v.uv = uvs[k]; v.tangent = { c * sgn, 0.0f, sn * sgn, 1.0f };
                    b.verts.push_back(v);
                }
                b.indices.push_back(base+0); b.indices.push_back(base+1); b.indices.push_back(base+2);
                b.indices.push_back(base+0); b.indices.push_back(base+2); b.indices.push_back(base+3);
            }
        };
        // Major OKC downtown & Bricktown intersections (strictly on sidewalk corners, x/z offset ±14.2m from road centerline)
        // v4.3.0 fix: next intersections out from Broadway & Reno on the 1:1 grid (x=-136.2 / +134.1, z=-136.2 / +134.1)
        constexpr float kSigW_X = physics::kOkcRoadCoords[6], kSigE_X = physics::kOkcRoadCoords[8];
        constexpr float kSigW = kSigW_X + 14.2f; // -122.0 (east sidewalk corner of the x=-136.2 road)
        constexpr float kSigE = kSigE_X - 14.2f; // +119.9 (west sidewalk corner of the x=+134.1 road)
        addOkcSignPost(-14.2f,  14.2f, 0.0f,    0.01953f, 0.01953f, 0.22461f, 0.29297f, 1.35f, 1.35f, 3.85f); // I-35 Oklahoma shield
        addOkcSignPost( 14.2f, -14.2f, 1.5708f, 0.23926f, 0.01953f, 0.44434f, 0.29297f, 1.35f, 1.35f, 3.85f); // I-40 Oklahoma shield
        addOkcSignPost(-14.2f, -14.2f, 0.0f,    0.01953f, 0.55208f, 0.48828f, 0.64974f, 2.55f, 0.40f, 3.45f); // N Robinson Ave
        addOkcSignPost( 14.2f,  14.2f, 1.5708f, 0.01953f, 0.44531f, 0.48828f, 0.54297f, 2.55f, 0.40f, 3.45f); // W Reno Ave
        addOkcSignPost(  kSigE,  14.2f, 0.0f,    0.51172f, 0.44531f, 0.98047f, 0.54297f, 2.55f, 0.40f, 3.45f); // E Sheridan Ave (Bricktown Canal)
        addOkcSignPost(  kSigW,  14.2f, 0.0f,    0.45898f, 0.01953f, 0.71533f, 0.29297f, 1.45f, 1.16f, 3.85f); // I-240 Oklahoma shield
        addOkcSignPost(  kSigW, -14.2f, 1.5708f, 0.01953f, 0.33854f, 0.48828f, 0.43620f, 2.55f, 0.40f, 3.45f); // SE 83rd St (WD Distributing)
        addOkcSignPost(  kSigE,   kSigW, 0.0f,    0.37500f, 0.66667f, 0.62500f, 1.00000f, 1.35f, 1.35f, 3.85f); // US-77 Oklahoma shield
        addOkcSignPost(  kSigE,   kSigE, 1.5708f, 0.51172f, 0.33854f, 0.98047f, 0.43620f, 2.55f, 0.40f, 3.45f); // S Eastern Ave
        addOkcSignPost(  kSigW,   kSigE, 0.0f,    0.51172f, 0.55208f, 0.98047f, 0.64974f, 2.55f, 0.40f, 3.45f); // Mickey Mantle Dr
        addOkcSignPost( 14.2f,   kSigE, 0.0f,    0.71680f, 0.02604f, 0.98047f, 0.29948f, 1.55f, 1.20f, 3.75f); // OKC guide: Oklahoma City / Bricktown / SE 83rd St

        // v4.4.0 Street View / OSM pass: I-235 Oklahoma shield (downtown Centennial Expressway) and
        // verified real street blades, all mounted on sidewalk corners (+/-14.2 m from the 1:1 centerlines).
        {
            const float (&R)[15] = physics::kOkcRoadCoords;
            // Downtown: Broadway & Main, Walker & Sheridan
            addOkcSignPost(R[8] - 14.2f, R[6] + 14.2f, 1.5708f, 0.63477f, 0.67708f, 0.80859f, 0.71354f, 2.55f, 0.40f, 3.45f); // N Broadway Ave
            addOkcSignPost(R[4] + 14.2f, R[7] - 14.2f, 0.0f,    0.63477f, 0.75521f, 0.80859f, 0.79167f, 2.55f, 0.40f, 3.45f); // S Walker Ave
            addOkcSignPost(R[7] + 14.2f, R[6] - 14.2f, 1.5708f, 0.63477f, 0.83333f, 0.80859f, 0.86979f, 2.55f, 0.40f, 3.45f); // W Main St
            // Bricktown: Reno & Mickey Mantle side, Robinson south
            addOkcSignPost(R[9] - 14.2f, R[8] + 14.2f, 0.0f,    0.81641f, 0.91146f, 0.99023f, 0.94792f, 2.55f, 0.40f, 3.45f); // E Reno Ave
            addOkcSignPost(R[7] - 14.2f, R[8] - 14.2f, 1.5708f, 0.81641f, 0.83333f, 0.99023f, 0.86979f, 2.55f, 0.40f, 3.45f); // S Robinson Ave
            // I-40 corridor service streets
            addOkcSignPost(R[3] + 14.2f, R[9] - 14.2f, 0.0f,    0.63477f, 0.91146f, 0.80859f, 0.94792f, 2.55f, 0.40f, 3.45f); // S Shields Blvd
            addOkcSignPost(R[2] - 14.2f, R[10] + 14.2f, 1.5708f,0.81641f, 0.67708f, 0.99023f, 0.71354f, 2.55f, 0.40f, 3.45f); // S Western Ave
            addOkcSignPost(R[5] + 14.2f, R[11] - 14.2f, 0.0f,   0.81641f, 0.75521f, 0.99023f, 0.79167f, 2.55f, 0.40f, 3.45f); // S Santa Fe Ave
            // I-235 Oklahoma shield near the north downtown / Auto Alley approach
            addOkcSignPost(R[7] + 14.2f, R[1] + 14.2f, 0.0f,    0.02930f, 0.69010f, 0.23438f, 0.96354f, 1.35f, 1.35f, 3.85f); // I-235 Oklahoma shield
            addOkcSignPost(R[10] - 14.2f, R[3] - 14.2f, 1.5708f, 0.02930f, 0.69010f, 0.23438f, 0.96354f, 1.35f, 1.35f, 3.85f); // I-235 Oklahoma shield (I-35 junction side)
        }

        // v4.0.0: Synchronized 3-Color OKC Traffic Signals at 12 major intersections (galvanized mast-arm poles at ±13.5m curb corners, 6.2m arm clearance!)
        m_trafficSignals.clear();
        struct SigSeed { float x, z, off; };
        // v4.3.0 fix: every signal sits on a real 1:1 intersection (physics::kOkcRoadCoords)
        static const SigSeed kOkcTrafficIntersections[12] = {
            {    0.0f,    0.0f, 0.0f }, // Broadway & Reno
            {  -136.2f,    0.0f, 4.5f }, // Robinson & Reno
            {   134.1f,    0.0f, 9.0f }, // Oklahoma & Reno (Bricktown)
            {  -136.2f,  -136.2f, 2.0f }, // Robinson & Sheridan
            {    0.0f,  -136.2f, 6.5f }, // Broadway & Sheridan
            {   134.1f,  -136.2f, 11.0f }, // Oklahoma & Sheridan
            { -406.5f, -270.3f, 3.0f }, // Walker & Main
            { -540.6f, -406.5f, 7.5f }, // Classen & NW 6th (Devon Tower)
            {    0.0f, -540.6f, 1.5f }, // Broadway & NW 16th (Auto Alley)
            {   134.1f,  539.4f, 5.0f }, // Oklahoma & SE 83rd (WD Distributing)
            { -406.5f,  269.1f, 8.0f }, // Walker & I-40 Service (Scissortail Park)
            {  269.1f,  -136.2f, 12.5f } // Walnut & Sheridan (Bricktown Canal)
        };
        for (const auto& sg : kOkcTrafficIntersections)
        {
            m_trafficSignals.push_back({ { sg.x, sg.z }, sg.off });
            float gy = physics::GetTerrainHeight(sg.x, sg.z);
            const float armY = gy + 6.2f; // >5.5m vertical clearance for trucks & tall dinos
            // Two diagonal curb-mounted mast-arm poles covering N-S and E-W traffic cleanly
            const float px1 = sg.x + 13.5f, pz1 = sg.z + 13.5f;
            const float px2 = sg.x - 13.5f, pz2 = sg.z - 13.5f;
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { px1, gy + 3.25f, pz1 }, { 0.24f, 6.5f, 0.24f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { px2, gy + 3.25f, pz2 }, { 0.24f, 6.5f, 0.24f }, false);
            // Horizontal cantilevered mast-arms (E-W and N-S)
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { sg.x + 7.2f, armY, pz1 }, { 12.6f, 0.18f, 0.18f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { px1, armY, sg.z + 7.2f }, { 0.18f, 0.18f, 12.6f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { sg.x - 7.2f, armY, pz2 }, { 12.6f, 0.18f, 0.18f }, false);
            AddBatchedBox(buckets, StaticMatBucket::LampPole, { px2, armY, sg.z - 7.2f }, { 0.18f, 0.18f, 12.6f }, false);
            // Signal housing boxes (3-lens vertical housings)
            AddBatchedBox(buckets, StaticMatBucket::DarkBronzeTower, { sg.x + 4.5f, armY - 0.55f, pz1 }, { 0.42f, 1.15f, 0.36f }, false);
            AddBatchedBox(buckets, StaticMatBucket::DarkBronzeTower, { px1, armY - 0.55f, sg.z + 4.5f }, { 0.36f, 1.15f, 0.42f }, false);
            AddBatchedBox(buckets, StaticMatBucket::DarkBronzeTower, { sg.x - 4.5f, armY - 0.55f, pz2 }, { 0.42f, 1.15f, 0.36f }, false);
            AddBatchedBox(buckets, StaticMatBucket::DarkBronzeTower, { px2, armY - 0.55f, sg.z - 4.5f }, { 0.36f, 1.15f, 0.42f }, false);
        }

        // v4.0.0: Overhead Green OKC Highway Gantries (I-40, I-35, Bricktown, SE 83rd St, US-77 Auto Alley, Devon Tower)
        // Strict 6.6m bottom clearance (>5.5m requirement) with solid steel curb truss towers at ±14.3m (outside 26m road ±13.0m)!
        auto addOverheadGantry = [&](float gx, float gz, bool spansNSRoad, float u0, float v0, float u1, float v1) {
            float gy = physics::GetTerrainHeight(gx, gz);
            const float kClearanceH = 6.6f; // Bottom of sign/truss beam (6.6m > 5.5m)
            const float kTrussH = 1.15f;
            const float kTowerH = kClearanceH + kTrussH + 0.6f;
            const float kHalfSpan = 14.3f;
            if (spansNSRoad)
            {
                AddBatchedBox(buckets, StaticMatBucket::LampPole, { gx - kHalfSpan, gy + kTowerH * 0.5f, gz }, { 0.48f, kTowerH, 0.48f }, true);
                AddBatchedBox(buckets, StaticMatBucket::LampPole, { gx + kHalfSpan, gy + kTowerH * 0.5f, gz }, { 0.48f, kTowerH, 0.48f }, true);
                AddBatchedBox(buckets, StaticMatBucket::LampPole, { gx, gy + kClearanceH + kTrussH * 0.5f, gz }, { kHalfSpan * 2.0f + 0.5f, 0.32f, 0.42f }, false);
                AddBatchedBox(buckets, StaticMatBucket::LampPole, { gx, gy + kClearanceH + kTrussH + 0.35f, gz }, { kHalfSpan * 2.0f + 0.5f, 0.22f, 0.38f }, false);
            }
            else
            {
                AddBatchedBox(buckets, StaticMatBucket::LampPole, { gx, gy + kTowerH * 0.5f, gz - kHalfSpan }, { 0.48f, kTowerH, 0.48f }, true);
                AddBatchedBox(buckets, StaticMatBucket::LampPole, { gx, gy + kTowerH * 0.5f, gz + kHalfSpan }, { 0.48f, kTowerH, 0.48f }, true);
                AddBatchedBox(buckets, StaticMatBucket::LampPole, { gx, gy + kClearanceH + kTrussH * 0.5f, gz }, { 0.42f, 0.32f, kHalfSpan * 2.0f + 0.5f }, false);
                AddBatchedBox(buckets, StaticMatBucket::LampPole, { gx, gy + kClearanceH + kTrussH + 0.35f, gz }, { 0.38f, 0.22f, kHalfSpan * 2.0f + 0.5f }, false);
            }
            // Double-sided reflective green OKC highway sign panel mounted on the overhead truss
            auto& b = buckets[static_cast<int>(StaticMatBucket::OkcSign)];
            float hw = 4.6f, hh = 1.05f;
            // Square route shields (I-40, US-77: atlas region aspect ~1:1) must keep their true aspect
            // instead of being stretched across the wide 9.2m x 2.1m guide-sign panel.
            const float texAspect = ((u1 - u0) * 2048.0f) / std::max(1.0f, (v1 - v0) * 1536.0f);
            if (texAspect < 1.6f) { hh = 1.35f; hw = hh * texAspect; }
            float sy = gy + kClearanceH + hh + 0.05f;
            float yaw = spansNSRoad ? 0.0f : 1.5708f;
            float c = std::cos(yaw), sn = std::sin(yaw);
            for (int side = 0; side < 2; ++side)
            {
                float nz = (side == 0) ? 0.28f : -0.28f;
                float sgn = (side == 0) ? 1.0f : -1.0f;
                uint32_t base = static_cast<uint32_t>(b.verts.size());
                // v4.4.0 Blocker 2 fix: CW winding for D3D11_CULL_BACK (FrontCounterClockwise=FALSE)
                // and outward-facing left-to-right UVs on BOTH front (side=0) and back (side=1) faces.
                XMFLOAT3 local[4] = {
                    {  hw * sgn,  hh, nz }, { -hw * sgn,  hh, nz },
                    { -hw * sgn, -hh, nz }, {  hw * sgn, -hh, nz }
                };
                XMFLOAT2 uvs[4] = { {u0, v0}, {u1, v0}, {u1, v1}, {u0, v1} };
                XMFLOAT3 wn = { -sn * sgn, 0.0f, c * sgn };
                for (int k = 0; k < 4; ++k)
                {
                    PbrVertex v = {};
                    v.pos = { gx + local[k].x * c - local[k].z * sn, sy + local[k].y, gz + local[k].x * sn + local[k].z * c };
                    v.normal = wn; v.uv = uvs[k]; v.tangent = { c * sgn, 0.0f, sn * sgn, 1.0f };
                    b.verts.push_back(v);
                }
                b.indices.push_back(base+0); b.indices.push_back(base+1); b.indices.push_back(base+2);
                b.indices.push_back(base+0); b.indices.push_back(base+2); b.indices.push_back(base+3);
            }
        };
        addOverheadGantry(  45.0f,  269.1f, false, 0.23926f, 0.01953f, 0.44434f, 0.29297f); // I-40 Oklahoma shield
        addOverheadGantry( 134.1f,  495.0f, true,  0.01953f, 0.33854f, 0.48828f, 0.43620f); // SE 83rd St
        addOverheadGantry(-225.0f,  269.1f, false, 0.23926f, 0.01953f, 0.44434f, 0.29297f); // I-40 Oklahoma shield
        addOverheadGantry(   0.0f, -495.0f, true,  0.37500f, 0.66667f, 0.62500f, 1.00000f); // US-77 Oklahoma shield
        addOverheadGantry( 225.0f, -136.2f, false, 0.51172f, 0.44531f, 0.98047f, 0.54297f); // E Sheridan Ave
        addOverheadGantry(-406.5f, -405.0f, true,  0.01953f, 0.55208f, 0.48828f, 0.64974f); // N Robinson Ave

        // Authentic Oklahoma red-clay soil shoulders & park beds along outer road verges
        for (float rx : { -198.0f, -108.0f, 108.0f, 198.0f })
        {
            float gy = physics::GetTerrainHeight(rx, 24.0f);
            AddBatchedBox(buckets, StaticMatBucket::RedSoil, { rx, gy + 0.03f, 24.0f }, { 4.2f, 0.08f, 18.0f }, false);
            AddBatchedBox(buckets, StaticMatBucket::RedSoil, { rx, gy + 0.03f, -24.0f }, { 4.2f, 0.08f, 18.0f }, false);
        }
        // v4.4.0 SE 83rd St corridor (Street View: gravel / red-dirt shoulders beside low industrial lots)
        {
            const float se83 = physics::kOkcRoadCoords[14];
            for (float rx = -900.0f; rx <= 900.0f; rx += 60.0f)
            {
                bool nearCross = false;
                for (float rc : physics::kOkcRoadCoords) if (std::fabs(rx - rc) < 26.0f) nearCross = true;
                if (nearCross) continue;
                for (float side : { -1.0f, 1.0f })
                {
                    float z = se83 + side * 21.5f; // beyond sidewalk outer edge (18.2 m)
                    if (std::fabs(z) > 1110.0f) continue;
                    float gy = physics::GetTerrainHeight(rx, z);
                    AddBatchedBox(buckets, StaticMatBucket::RedSoil, { rx, gy + 0.025f, z }, { 34.0f, 0.05f, 5.0f }, false);
                }
            }
        }
        // v4.4.0 Bricktown canal brick-paver promenade (Street View: brick paving along the canal walk)
        {
            const float cx = physics::kBricktownCanalX;
            for (float side : { -1.0f, 1.0f })
            {
                float x = cx + side * (physics::kBricktownCanalHalfW + 2.2f);
                float z = physics::kBricktownCanalZ;
                float gy = physics::GetTerrainHeight(x, z);
                AddBatchedBox(buckets, StaticMatBucket::BrickPaver, { x, gy + 0.02f, z }, { 3.6f, 0.04f, physics::kBricktownCanalHalfLen * 2.0f }, false);
            }
        }
    }

    // Outer OKC neighborhood props: trees, lamps, benches, hydrants, trashcans.
    {
        for (int ix = -6; ix <= 6; ++ix)
        {
            for (int iz = -6; iz <= 6; ++iz)
            {
                float x = ix * 150.0f;
                float z = iz * 150.0f;
                if (std::max(std::fabs(x), std::fabs(z)) < 620.0f) continue;
                if (std::max(std::fabs(x), std::fabs(z)) > 1050.0f) continue;
                float gy = physics::GetTerrainHeight(x, z);
                m_worldProps.push_back({ { x + 18.0f, gy, z + 16.0f }, 0.2f * ix, 1.0f, WorldPropKind::TreeOak });
                m_worldProps.push_back({ { x - 16.0f, gy, z + 18.0f }, 0.4f * iz, 1.05f, WorldPropKind::TreePine });
                m_worldProps.push_back({ { x + 14.0f, gy, z - 14.0f }, 0.0f, 1.0f, WorldPropKind::StreetLamp });
                m_worldProps.push_back({ { x - 12.0f, gy, z - 15.0f }, 0.3f, 1.0f, WorldPropKind::Bench });
                m_worldProps.push_back({ { x + 8.0f, gy, z - 18.0f }, 0.0f, 1.0f, WorldPropKind::Hydrant });
                m_worldProps.push_back({ { x - 8.0f, gy, z + 12.0f }, 0.5f, 1.0f, WorldPropKind::Trashcan });
            }
        }
    }

    // =========================================================================
    // v4.1.0 GTA 6 WORLD-DENSITY PASS (0 EXTRA STATIC DRAW CALLS!)
    // Paved city-block pads & sidewalks, asphalt parking lots with white stall
    // lines, suburban driveways, rooftop HVACs/parapets/water towers, Oklahoma
    // River & Bricktown Canal + bridges, and 2,400+ lush trees & shrub clusters!
    // =========================================================================
    {
        // v4.3.0 fix: single source of truth = physics::kOkcRoadCoords (1:1 uncompressed OKC grid)
        const float (&kOkcRoads)[15] = physics::kOkcRoadCoords;
        constexpr float kRiverZ = physics::kOklahomaRiverZ;
        auto nearAnyRoad = [&](float px, float pz, float pad) -> bool {
            for (int i = 0; i < 15; ++i)
            {
                if (std::fabs(px - kOkcRoads[i]) < pad || std::fabs(pz - kOkcRoads[i]) < pad) return true;
            }
            if (std::fabs(pz - 125.0f) < pad + 4.0f) return true; // I-40 corridor
            if (std::fabs(pz - physics::kOklahomaRiverZ) < physics::kOklahomaRiverHalfW + 2.0f) return true; // Oklahoma River
            if (std::fabs(px - physics::kBricktownCanalX) < physics::kBricktownCanalHalfW + 4.0f &&
                std::fabs(pz - physics::kBricktownCanalZ) < physics::kBricktownCanalHalfLen + 2.0f) return true; // Bricktown Canal
            return false;
        };
        auto insideAnyBuilding = [&](float px, float pz, float pad) -> bool {
            for (const auto& b : gp.destructibleBuildings)
            {
                if (std::fabs(px - b.center.x) < (b.width * 0.5f + pad) &&
                    std::fabs(pz - b.center.z) < (b.depth * 0.5f + pad))
                    return true;
            }
            return false;
        };

        // 1) Oklahoma River (mid-block, width=34m) + Bricktown Canal + Concrete Bridges
        {
            constexpr float kCanalX = physics::kBricktownCanalX, kCanalZ = physics::kBricktownCanalZ;
            constexpr float kCanalLen = physics::kBricktownCanalHalfLen * 2.0f;
            float riverY = physics::GetTerrainHeight(0.0f, kRiverZ) - 0.18f;
            AddBatchedBox(buckets, StaticMatBucket::Water, { 0.0f, riverY, kRiverZ }, { 1420.0f, 0.35f, physics::kOklahomaRiverHalfW * 2.0f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Concrete, { 0.0f, riverY + 0.22f, kRiverZ - 18.0f }, { 1420.0f, 0.45f, 2.6f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Concrete, { 0.0f, riverY + 0.22f, kRiverZ + 18.0f }, { 1420.0f, 0.45f, 2.6f }, false);
            // Bricktown Canal running N-S, mid-block between the x=0 and x=134.1 1:1 roads
            float canalY = physics::GetTerrainHeight(kCanalX, kCanalZ) - 0.14f;
            AddBatchedBox(buckets, StaticMatBucket::Water, { kCanalX, canalY, kCanalZ }, { physics::kBricktownCanalHalfW * 2.0f, 0.30f, kCanalLen }, false);
            AddBatchedBox(buckets, StaticMatBucket::BrickPaver, { kCanalX - 7.8f, canalY + 0.24f, kCanalZ }, { 3.6f, 0.38f, kCanalLen + 3.0f }, false);
            AddBatchedBox(buckets, StaticMatBucket::BrickPaver, { kCanalX + 7.8f, canalY + 0.24f, kCanalZ }, { 3.6f, 0.38f, kCanalLen + 3.0f }, false);
            // Concrete road bridges over Oklahoma River at every N-S arterial
            for (int i = 0; i < 15; ++i)
            {
                float rx = kOkcRoads[i];
                float by = physics::GetTerrainHeight(rx, kRiverZ) + 0.25f;
                AddBatchedBox(buckets, StaticMatBucket::Asphalt, { rx, by, kRiverZ }, { 16.0f, 0.45f, 40.0f }, false);
                AddBatchedBox(buckets, StaticMatBucket::Concrete, { rx - 8.8f, by + 0.55f, kRiverZ }, { 1.2f, 1.15f, 40.0f }, false);
                AddBatchedBox(buckets, StaticMatBucket::Concrete, { rx + 8.8f, by + 0.55f, kRiverZ }, { 1.2f, 1.15f, 40.0f }, false);
            }
        }

        // 2) Paved City Blocks, Concrete Sidewalks, Asphalt Parking Lots + Painted White Stall Lines & Driveways
        for (int ix = 0; ix < 14; ++ix)
        {
            for (int iz = 0; iz < 14; ++iz)
            {
                float x0 = kOkcRoads[ix] + physics::kSidewalkOuterHalf;
                float x1 = kOkcRoads[ix + 1] - physics::kSidewalkOuterHalf;
                float z0 = kOkcRoads[iz] + physics::kSidewalkOuterHalf;
                float z1 = kOkcRoads[iz + 1] - physics::kSidewalkOuterHalf;
                float bw = x1 - x0;
                float bd = z1 - z0;
                if (bw < 22.0f || bd < 22.0f) continue;
                float cx = 0.5f * (x0 + x1);
                float cz = 0.5f * (z0 + z1);
                if (std::fabs(cz - 125.0f) < 28.0f) continue; // I-40
                if (std::fabs(cz - kRiverZ) < 28.0f) continue; // Oklahoma River
                if (std::fabs(cx - physics::kBricktownCanalX) < 16.0f && std::fabs(cz - physics::kBricktownCanalZ) < physics::kBricktownCanalHalfLen + 16.0f) continue; // Bricktown Canal
                if (physics::Dist2D({ cx, 0, cz }, gp.arenaCenter) < gp.arenaRadius + 24.0f) continue;
                // Keep Myriad Gardens (-45,45) and Scissortail Park (-195,140) lush grass parks!
                bool isPark = (physics::Dist2D({ cx, 0, cz }, { -45.0f, 0, 45.0f }) < 58.0f) ||
                              (physics::Dist2D({ cx, 0, cz }, { -195.0f, 0, 140.0f }) < 68.0f);
                float gy = physics::GetTerrainHeight(cx, cz);

                // Every block gets crisp concrete perimeter sidewalks (3.8m wide)
                StaticMatBucket walkMat = (cx > 85.0f && cx < 275.0f && cz > -185.0f && cz < 95.0f)
                    ? StaticMatBucket::BrickPaver : StaticMatBucket::Concrete;
                AddBatchedBox(buckets, walkMat, { cx, gy + 0.08f, z0 + 1.9f }, { bw, 0.16f, 3.8f }, false);
                AddBatchedBox(buckets, walkMat, { cx, gy + 0.08f, z1 - 1.9f }, { bw, 0.16f, 3.8f }, false);
                AddBatchedBox(buckets, walkMat, { x0 + 1.9f, gy + 0.08f, cz }, { 3.8f, 0.16f, bd }, false);
                AddBatchedBox(buckets, walkMat, { x1 - 1.9f, gy + 0.08f, cz }, { 3.8f, 0.16f, bd }, false);
                if (isPark) continue;

                float distCore = std::hypot(cx + 140.0f, cz + 110.0f);
                if (distCore < 320.0f)
                {
                    // Downtown / Bricktown / Midtown: full paved concrete block pad + asphalt parking lot with painted white stall lines!
                    AddBatchedBox(buckets, walkMat, { cx, gy + 0.022f, cz }, { bw - 4.0f, 0.08f, bd - 4.0f }, false);
                    if (((ix + iz) & 1) == 0 && bw > 44.0f && bd > 44.0f)
                    {
                        float lotW = bw * 0.42f;
                        float lotD = bd * 0.36f;
                        float lx = cx + bw * 0.18f;
                        float lz = cz + bd * 0.20f;
                        AddBatchedBox(buckets, StaticMatBucket::Asphalt, { lx, gy + 0.09f, lz }, { lotW, 0.05f, lotD }, false);
                        int stalls = std::min(7, std::max(3, (int)(lotW / 3.4f)));
                        for (int s = 0; s < stalls; ++s)
                        {
                            float sx = lx - lotW * 0.42f + s * (lotW * 0.84f / std::max(1, stalls - 1));
                            AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { sx, gy + 0.125f, lz - lotD * 0.22f }, { 0.16f, 0.02f, lotD * 0.36f }, false);
                            AddBatchedBox(buckets, StaticMatBucket::PaintWhite, { sx, gy + 0.125f, lz + lotD * 0.22f }, { 0.16f, 0.02f, lotD * 0.36f }, false);
                        }
                    }
                }
                else
                {
                    // Suburban / Commercial outer blocks: neighborhood concrete driveways & mid-block service alleys
                    AddBatchedBox(buckets, StaticMatBucket::Asphalt, { cx, gy + 0.05f, cz }, { bw - 8.0f, 0.06f, 5.2f }, false);
                    for (int d = -1; d <= 1; ++d)
                    {
                        float dx = cx + d * (bw * 0.26f);
                        AddBatchedBox(buckets, StaticMatBucket::Concrete, { dx, gy + 0.06f, z0 + 9.5f }, { 3.6f, 0.07f, 12.0f }, false);
                        AddBatchedBox(buckets, StaticMatBucket::Concrete, { dx, gy + 0.06f, z1 - 9.5f }, { 3.6f, 0.07f, 12.0f }, false);
                    }
                }
            }
        }

        // 3) Rooftop Parapets, HVAC Units, Stairwell Penthouses & Water Towers on flat commercial/downtown buildings
        for (size_t bi = 0; bi < gp.destructibleBuildings.size(); ++bi)
        {
            const auto& b = gp.destructibleBuildings[bi];
            if (b.height < 9.5f) continue; // skip small pitched-roof houses
            float topY = b.center.y + b.height;
            // Raised concrete parapet rim
            AddBatchedBox(buckets, StaticMatBucket::Concrete, { b.center.x, topY + 0.45f, b.center.z - b.depth * 0.48f }, { b.width, 0.9f, 0.55f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Concrete, { b.center.x, topY + 0.45f, b.center.z + b.depth * 0.48f }, { b.width, 0.9f, 0.55f }, false);
            // Rooftop HVAC bank + stairwell penthouse
            float hvacW = std::min(4.2f, b.width * 0.26f);
            float hvacD = std::min(3.4f, b.depth * 0.24f);
            AddBatchedBox(buckets, StaticMatBucket::MetalWarehouse, { b.center.x - b.width * 0.18f, topY + 0.95f, b.center.z - b.depth * 0.14f }, { hvacW, 1.9f, hvacD }, false);
            if (b.width > 16.0f && b.depth > 16.0f)
            {
                AddBatchedBox(buckets, StaticMatBucket::Concrete, { b.center.x + b.width * 0.18f, topY + 1.55f, b.center.z + b.depth * 0.16f }, { b.width * 0.24f, 3.1f, b.depth * 0.22f }, false);
            }
        }

        // 4) Dense Real Artist-Made CC0 3D Trees & Shrubbery Everywhere (ZERO boxy/cube placeholder canopies!)
        // Uses ONLY Poly Haven CC0 tree_oak.glb, tree_pine.glb & bush.glb in m_worldProps with crisp frustum + split-screen LOD culling for locked 60 FPS!
        uint32_t treeSeed = 0x4106C17Au;
        auto nextRand = [&]() -> float {
            treeSeed = treeSeed * 1664525u + 1013904223u;
            return float((treeSeed >> 8) & 0xFFFFu) / 65535.0f;
        };
        int denseTreesPlaced = 0;
        // A. Street-lining real CC0 3D sidewalk trees & shrubs along all 15 OKC arterials
        for (int r = 0; r < 15; ++r)
        {
            float roadPos = kOkcRoads[r];
            for (float along = -980.0f; along <= 980.0f; along += 28.0f)
            {
                for (int side = -1; side <= 1; side += 2)
                {
                    float tx = roadPos + side * 15.6f; // sidewalk center (road half-width 13.0m)
                    float tz = along + (nextRand() - 0.5f) * 4.5f;
                    if (!nearAnyRoad(tx, tz, physics::kRoadHalfWidth) && !insideAnyBuilding(tx, tz, 2.6f) && std::fabs(tz - kRiverZ) > 20.0f)
                    {
                        float gy = physics::GetTerrainHeight(tx, tz);
                        float sc = 0.88f + nextRand() * 0.52f;
                        WorldPropKind pk = (nextRand() < 0.62f) ? WorldPropKind::TreeOak : (nextRand() < 0.84f ? WorldPropKind::TreePine : WorldPropKind::Bush);
                        m_worldProps.push_back({ { tx, gy, tz }, nextRand() * 6.283f, sc, pk });
                        denseTreesPlaced++;
                    }
                    float tx2 = along + (nextRand() - 0.5f) * 4.5f;
                    float tz2 = roadPos + side * 15.6f; // sidewalk center (road half-width 13.0m)
                    if (!nearAnyRoad(tx2, tz2, physics::kRoadHalfWidth) && !insideAnyBuilding(tx2, tz2, 2.6f) && std::fabs(tz2 - kRiverZ) > 20.0f)
                    {
                        float gy = physics::GetTerrainHeight(tx2, tz2);
                        float sc = 0.86f + nextRand() * 0.50f;
                        WorldPropKind pk = (nextRand() < 0.60f) ? WorldPropKind::TreeOak : (nextRand() < 0.82f ? WorldPropKind::TreePine : WorldPropKind::Bush);
                        m_worldProps.push_back({ { tx2, gy, tz2 }, nextRand() * 6.283f, sc, pk });
                        denseTreesPlaced++;
                    }
                }
            }
        }
        // B. Dense real CC0 3D trees & bushes filling yards, Scissortail Park, Myriad Botanical Gardens & Oklahoma River banks
        for (float gx = -975.0f; gx <= 975.0f; gx += 26.0f)
        {
            for (float gz = -975.0f; gz <= 975.0f; gz += 26.0f)
            {
                float tx = gx + (nextRand() - 0.5f) * 14.0f;
                float tz = gz + (nextRand() - 0.5f) * 14.0f;
                if (nearAnyRoad(tx, tz, physics::kRoadHalfWidth)) continue;
                if (insideAnyBuilding(tx, tz, 2.8f)) continue;
                if (std::fabs(tz - kRiverZ) < 19.0f) continue;
                if (physics::Dist2D({ tx, 0, tz }, gp.arenaCenter) < gp.arenaRadius + 16.0f) continue;
                bool isParkOrBank = (std::fabs(tz - kRiverZ) < 38.0f) ||
                                    (physics::Dist2D({ tx, 0, tz }, { -45.0f, 0, 45.0f }) < 64.0f) ||
                                    (physics::Dist2D({ tx, 0, tz }, { -195.0f, 0, 140.0f }) < 74.0f);
                if (!isParkOrBank && nextRand() > 0.65f) continue;
                float gy = physics::GetTerrainHeight(tx, tz);
                float sc = (isParkOrBank ? 1.05f : 0.88f) + nextRand() * 0.62f;
                bool isBush = (nextRand() < 0.34f);
                WorldPropKind pk = isBush ? WorldPropKind::Bush : (nextRand() < 0.66f ? WorldPropKind::TreeOak : WorldPropKind::TreePine);
                m_worldProps.push_back({ { tx, gy, tz }, nextRand() * 6.283f, sc, pk });
                denseTreesPlaced++;
            }
        }
    }

    // Enclosed instanced Paycom arena: ground, walls, and stands so the battle is inside the coliseum.
    {
        float ax = GameplayState::ARENA_INST_X, az = GameplayState::ARENA_INST_Z, R = GameplayState::ARENA_INST_RADIUS;
        AddBatchedBox(buckets, StaticMatBucket::Grass, { ax, -0.24f, az }, { 420.0f, 0.4f, 420.0f }, false);
        AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { ax, -0.12f, az }, { R * 1.9f, 0.2f, R * 1.9f }, false);
        const float wallH = 28.0f;
        AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { ax, wallH * 0.5f, az - (R + 28.0f) }, { (R + 34.0f) * 2.0f, wallH, 4.0f }, true);
        AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { ax, wallH * 0.5f, az + (R + 28.0f) }, { (R + 34.0f) * 2.0f, wallH, 4.0f }, true);
        AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { ax - (R + 28.0f), wallH * 0.5f, az }, { 4.0f, wallH, (R + 34.0f) * 2.0f }, true);
        AddBatchedBox(buckets, StaticMatBucket::ArenaStone, { ax + (R + 28.0f), wallH * 0.5f, az }, { 4.0f, wallH, (R + 34.0f) * 2.0f }, true);
        for (int tier = 0; tier < 4; ++tier)
        {
            float rr = R + 8.0f + tier * 5.0f;
            float hy = 2.0f + tier * 3.2f;
            AddBatchedBox(buckets, StaticMatBucket::Concrete, { ax, hy, az - rr }, { rr * 1.7f, 2.4f, 4.2f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Concrete, { ax, hy, az + rr }, { rr * 1.7f, 2.4f, 4.2f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Concrete, { ax - rr, hy, az }, { 4.2f, 2.4f, rr * 1.7f }, false);
            AddBatchedBox(buckets, StaticMatBucket::Concrete, { ax + rr, hy, az }, { 4.2f, 2.4f, rr * 1.7f }, false);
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


    gp.pendingLoadedBuildings.clear();
    gp.buildingMeshDirty = false;
}

bool CityWorld::Init(ID3D11Device* device, ID3D11DeviceContext* ctx, const AssetResolver& resolver, GameplayState& gp)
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

    loadPbrMat(StaticMatBucket::Asphalt,  "asphalt",  0.88f, 0.0f, 2.4f);
    loadPbrMat(StaticMatBucket::Concrete, "concrete", 0.85f, 0.0f, 1.0f);
    loadPbrMat(StaticMatBucket::Brick,    "brick",    0.82f, 0.0f, 1.0f);
    loadPbrMat(StaticMatBucket::Grass,    "grass",    0.92f, 0.0f, -0.34f); // negative uvScale = grass: larger tiles + macro variation in pbr.hlsl
    loadPbrMat(StaticMatBucket::Bark,     "bark",     0.94f, 0.0f, 1.0f);
    loadPbrMat(StaticMatBucket::BrickPaver, "paver",  0.80f, 0.0f, 1.45f);
    m_materials[static_cast<int>(StaticMatBucket::Asphalt)].surfaceType  = 6; // RoadAsphalt
    m_materials[static_cast<int>(StaticMatBucket::Concrete)].surfaceType = 5; // BuildingFacade
    m_materials[static_cast<int>(StaticMatBucket::Brick)].surfaceType    = 5; // BuildingFacade

    // Transparent reflective storefront/skyscraper glass
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::Glass)];
        m.baseColorFactor = { 0.18f, 0.22f, 0.27f, 1.0f };
        m.metallicFactor = 0.18f;
        m.roughnessFactor = 0.22f;
        m.isTransparent = false;
        m.isGlass = true;
    }
    {
        // v3.5.0: Real 2K CC0 photographic foliage PBR texture
        loadPbrMat(StaticMatBucket::Foliage, "foliage", 0.84f, 0.0f, 1.40f);
        m_materials[static_cast<int>(StaticMatBucket::Foliage)].baseColorFactor = { 0.96f, 1.00f, 0.94f, 1.0f };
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
        m.baseColorFactor = { 0.08f, 0.28f, 0.38f, 1.0f };
        m.metallicFactor = 0.08f;
        m.roughnessFactor = 0.08f;
        m.surfaceType = 2; // Explicit Water shader ONLY on actual water meshes!
    }
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::RedAccent)];
        m.baseColorFactor = { 0.86f, 0.16f, 0.16f, 1.0f };
        m.metallicFactor = 0.25f;
        m.roughnessFactor = 0.38f;
    }

    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::SatelliteGround)];
        // v3.5.0 fix: reuse already-loaded Grass SRV (saves ~22.4 MB duplicate uncompressed GPU VRAM)
        m.baseColorSRV = m_materials[static_cast<int>(StaticMatBucket::Grass)].baseColorSRV;
        if (!m.baseColorSRV) m.baseColorSRV = m_materials[static_cast<int>(StaticMatBucket::Concrete)].baseColorSRV;
        m.baseColorFactor = { 1.0f, 1.0f, 1.0f, 1.0f };
        m.metallicFactor = 0.0f;
        m.roughnessFactor = 0.92f;
        m.uvScale = 1.0f;
        m.surfaceType = 4; // Explicit SatelliteGround (crisp charcoal asphalt + concrete joints, ZERO cyan!)
    }
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::RoadLabel)];
        m.baseColorSRV = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/road_labels.png"));
        m.baseColorFactor = { 1, 1, 1, 1 };
        m.roughnessFactor = 0.86f;
        m.uvScale = 1.0f;
    }
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::StorefrontSign)];
        m.baseColorSRV = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/okc_storefronts.jpg"));
        m.baseColorFactor = { 1.0f, 1.0f, 1.0f, 1.0f };
        m.roughnessFactor = 0.36f;
        m.emissiveBoost = 0.08f;
        m.uvScale = 1.0f;
    }
    {
        // v3.5.0: Real 2K CC0 corrugated galvanized metal PBR set for OKC warehouses & WD Distributing
        loadPbrMat(StaticMatBucket::MetalWarehouse, "metal_corrugated", 0.50f, 0.44f, 1.25f);
        auto& m = m_materials[static_cast<int>(StaticMatBucket::MetalWarehouse)];
        m.baseColorFactor = { 0.86f, 0.88f, 0.90f, 1.0f };
        m.surfaceType = 0;
    }
    {
        // v3.5.0: Real 2K CC0 Oklahoma Art Deco limestone masonry PBR set
        loadPbrMat(StaticMatBucket::Limestone, "limestone", 0.84f, 0.0f, 1.15f);
        auto& m = m_materials[static_cast<int>(StaticMatBucket::Limestone)];
        m.baseColorFactor = { 0.94f, 0.90f, 0.82f, 1.0f };
        m.surfaceType = 5;
    }
    {
        // v3.5.0: Real 2K CC0 weathered stucco/plaster residential siding PBR set
        loadPbrMat(StaticMatBucket::ResidentialSiding, "siding", 0.86f, 0.0f, 1.10f);
        auto& m = m_materials[static_cast<int>(StaticMatBucket::ResidentialSiding)];
        m.baseColorFactor = { 0.90f, 0.86f, 0.80f, 1.0f };
        m.surfaceType = 0;
    }
    {
        // v3.5.0: Real 2K CC0 Oklahoma red-clay soil PBR set
        loadPbrMat(StaticMatBucket::RedSoil, "red_soil", 0.94f, 0.0f, 0.85f);
        m_materials[static_cast<int>(StaticMatBucket::RedSoil)].baseColorFactor = { 1.0f, 0.96f, 0.92f, 1.0f };
    }
    {
        // v3.5.0: Authentic OKC Interstate Shields (I-35/I-40/I-240/US-77) & MUTCD Green Street Signs
        auto& m = m_materials[static_cast<int>(StaticMatBucket::OkcSign)];
        m.baseColorSRV = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/okc_signs.png"));
        m.baseColorFactor = { 1.0f, 1.0f, 1.0f, 1.0f };
        m.metallicFactor = 0.14f;
        m.roughnessFactor = 0.28f;
        m.emissiveBoost = 0.06f; // subtle retro-reflective sheen at night
        m.uvScale = 1.0f;
        m.alphaCutoff = 0.40f; // v4.2.0: discard transparent atlas background so shield/blade silhouettes stay clean
    }
    {
        // v3.5.0: Authentic OKLAHOMA CITY POLICE cruiser livery & Oklahoma license plates
        auto& m = m_materials[static_cast<int>(StaticMatBucket::PoliceDecal)];
        m.baseColorSRV = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/okc_police_decal.png"));
        m.baseColorFactor = { 1.0f, 1.0f, 1.0f, 1.0f };
        m.metallicFactor = 0.12f;
        m.roughnessFactor = 0.24f;
        m.uvScale = 1.0f;
        m_policeDecalSRV = m.baseColorSRV;
    }
    {
        auto& m = m_materials[static_cast<int>(StaticMatBucket::DarkBronzeTower)];
        m.baseColorFactor = { 0.34f, 0.29f, 0.24f, 1.0f }; // Distinct Downtown OKC bronze/steel office towers
        m.metallicFactor = 0.42f;
        m.roughnessFactor = 0.22f;
        m.isGlass = true;
        m.surfaceType = 1;
    }

    m_skySRV = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/sky_equirect.jpg"));
    m_smokeSRV = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/smoke_puff.png"));
    m_contactShadowSRV = LoadTextureFromFile(device, ctx, resolver.Resolve("textures/contact_shadow.png"));
    {
        PbrVertex qv[4] = {};
        qv[0].pos = { -0.5f,  0.5f, 0.0f }; qv[0].normal = { 0, 0, -1 }; qv[0].uv = { 0, 0 }; qv[0].tangent = { 1, 0, 0, 1 };
        qv[1].pos = {  0.5f,  0.5f, 0.0f }; qv[1].normal = { 0, 0, -1 }; qv[1].uv = { 1, 0 }; qv[1].tangent = { 1, 0, 0, 1 };
        qv[2].pos = {  0.5f, -0.5f, 0.0f }; qv[2].normal = { 0, 0, -1 }; qv[2].uv = { 1, 1 }; qv[2].tangent = { 1, 0, 0, 1 };
        qv[3].pos = { -0.5f, -0.5f, 0.0f }; qv[3].normal = { 0, 0, -1 }; qv[3].uv = { 0, 1 }; qv[3].tangent = { 1, 0, 0, 1 };
        uint32_t qi[6] = { 0, 1, 2, 0, 2, 3 };
        D3D11_BUFFER_DESC vbd = { sizeof(qv), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };
        D3D11_SUBRESOURCE_DATA vi = { qv, 0, 0 };
        device->CreateBuffer(&vbd, &vi, &m_quadVB);
        D3D11_BUFFER_DESC ibd = { sizeof(qi), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0 };
        D3D11_SUBRESOURCE_DATA ii = { qi, 0, 0 };
        device->CreateBuffer(&ibd, &ii, &m_quadIB);

        // v3.5.0: UV-cropped quad VBs for Oklahoma license plate (bottom-left) & OKC Police side livery (top half)
        auto makeCroppedQuad = [&](float u0, float v0, float u1, float v1, ComPtr<ID3D11Buffer>& outVB) {
            PbrVertex cv[4] = {};
            cv[0].pos = { -0.5f,  0.5f, 0.0f }; cv[0].normal = { 0, 0, -1 }; cv[0].uv = { u0, v0 }; cv[0].tangent = { 1, 0, 0, 1 };
            cv[1].pos = {  0.5f,  0.5f, 0.0f }; cv[1].normal = { 0, 0, -1 }; cv[1].uv = { u1, v0 }; cv[1].tangent = { 1, 0, 0, 1 };
            cv[2].pos = {  0.5f, -0.5f, 0.0f }; cv[2].normal = { 0, 0, -1 }; cv[2].uv = { u1, v1 }; cv[2].tangent = { 1, 0, 0, 1 };
            cv[3].pos = { -0.5f, -0.5f, 0.0f }; cv[3].normal = { 0, 0, -1 }; cv[3].uv = { u0, v1 }; cv[3].tangent = { 1, 0, 0, 1 };
            D3D11_BUFFER_DESC bd = { sizeof(cv), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };
            D3D11_SUBRESOURCE_DATA sd = { cv, 0, 0 };
            device->CreateBuffer(&bd, &sd, &outVB);
        };
        makeCroppedQuad(0.02f, 0.54f, 0.48f, 0.96f, m_plateQuadVB);
        makeCroppedQuad(0.01f, 0.02f, 0.99f, 0.49f, m_policeSideQuadVB);
    }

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

    RebuildStaticCityGeometry(device, resolver, gp);

    // ================================================================
    // LOAD GLB MODELS VIA AssetResolver (Wi-Fi content override ready!)
    // ================================================================
    m_playerModel.Load(device, ctx, resolver.Resolve("models/soldier.glb"));
    m_playerIdle = m_playerModel.FindAnimation("idle");
    m_playerWalk = m_playerModel.FindAnimation("walk");
    m_playerRun  = m_playerModel.FindAnimation("run");
    m_playerRide = m_playerModel.FindAnimation("ride");

    // v4.2.0: Rocketbox crowd variety + OKCPD officer. soldier.glb stays the playable character.
    {
        static const char* kCitizenFiles[6] = {
            "models/citizen_male_casual_01.glb",
            "models/citizen_female_casual_01.glb",
            "models/citizen_female_business_01.glb",
            "models/citizen_male_construction_01.glb",
            "models/citizen_male_delivery_01.glb",
            "models/officer_male_police_01.glb"
        };
        for (int ci = 0; ci < 6; ++ci)
        {
            m_citizenModels[ci].Load(device, ctx, resolver.Resolve(kCitizenFiles[ci]));
            if (m_citizenModels[ci].IsLoaded())
            {
                m_citizenIdle[ci] = m_citizenModels[ci].FindAnimation("idle");
                m_citizenWalk[ci] = m_citizenModels[ci].FindAnimation("walk");
                m_citizenRun[ci]  = m_citizenModels[ci].FindAnimation("run");
            }
        }
    }

    m_eggModel.Load(device, ctx, resolver.Resolve("models/dino_egg.glb"));
    m_saddleModel.Load(device, ctx, resolver.Resolve("models/saddle.glb"));
    m_saddleModel.SetAutoGround(false);
    // v4.2.0 fitted battle armor shells (surface-fitted per dinosaur model, tiers 1..3)
    {
        static const char* kArmorModels[12] = { "brachiosaurus", "trex", "triceratops", "velociraptor", "stegosaurus", "pteranodon",
                                               "dilophosaurus", "carnotaurus", "pachycephalosaurus", "allosaurus", "diplodocus", "quetzalcoatlus" };
        for (const char* mn : kArmorModels)
            for (int t = 1; t <= 3; ++t)
            {
                std::string key = std::string(mn) + "_t" + std::to_string(t);
                auto mdl = std::make_unique<GltfModel>();
                mdl->Load(device, ctx, resolver.Resolve("models/dino_armor_" + key + ".glb"));
                mdl->SetAutoGround(false);
                m_dinoArmorModels[key] = std::move(mdl);
            }
    }
    m_gunModels[0].Load(device, ctx, resolver.Resolve("models/gun_pistol.glb"));
    m_gunModels[1].Load(device, ctx, resolver.Resolve("models/gun_shotgun.glb"));
    m_gunModels[2].Load(device, ctx, resolver.Resolve("models/gun_assault_rifle.glb"));
    m_gunModels[3].Load(device, ctx, resolver.Resolve("models/gun_sniper_rifle.glb"));
    m_gunModels[4].Load(device, ctx, resolver.Resolve("models/gun_rocket_launcher.glb"));
    for (int gi = 0; gi < 5; ++gi) m_gunModels[gi].SetAutoGround(false);
    // v2.5: Load all 6 distinct sculpted modern 3D .glb vehicle classes (ZERO blocky cars!)
    m_carModels[0].LoadVehicle(device, ctx, resolver.Resolve("models/car_sedan.glb"));
    m_carModels[1].LoadVehicle(device, ctx, resolver.Resolve("models/car_pickup.glb"));
    m_carModels[2].LoadVehicle(device, ctx, resolver.Resolve("models/car_suv.glb"));
    m_carModels[3].LoadVehicle(device, ctx, resolver.Resolve("models/car_concept.glb"));
    m_carModels[4].LoadVehicle(device, ctx, resolver.Resolve("models/car_muscle.glb"));
    m_carModels[5].LoadVehicle(device, ctx, resolver.Resolve("models/car_police.glb"));
    m_carModels[6].LoadVehicle(device, ctx, resolver.Resolve("models/car_hatchback.glb"));
    m_carModels[7].LoadVehicle(device, ctx, resolver.Resolve("models/car_wagon.glb"));
    m_carModels[8].LoadVehicle(device, ctx, resolver.Resolve("models/car_van.glb"));
    m_carModels[9].LoadVehicle(device, ctx, resolver.Resolve("models/car_minivan.glb"));
    m_carModels[10].LoadVehicle(device, ctx, resolver.Resolve("models/car_streetcoupe.glb"));
    m_carModels[11].LoadVehicle(device, ctx, resolver.Resolve("models/car_offroad.glb"));

    // v3.0: Load real Poly Haven CC0 3D-scanned trees, foliage & urban street props
    m_worldPropModels[static_cast<int>(WorldPropKind::TreeOak)].Load(device, ctx, resolver.Resolve("models/tree_oak.glb"));
    m_worldPropModels[static_cast<int>(WorldPropKind::TreePine)].Load(device, ctx, resolver.Resolve("models/tree_pine.glb"));
    m_worldPropModels[static_cast<int>(WorldPropKind::Bush)].Load(device, ctx, resolver.Resolve("models/bush.glb"));
    m_worldPropModels[static_cast<int>(WorldPropKind::StreetLamp)].Load(device, ctx, resolver.Resolve("models/streetlamp.glb"));
    m_worldPropModels[static_cast<int>(WorldPropKind::Bench)].Load(device, ctx, resolver.Resolve("models/bench.glb"));
    m_worldPropModels[static_cast<int>(WorldPropKind::Hydrant)].Load(device, ctx, resolver.Resolve("models/hydrant.glb"));
    m_worldPropModels[static_cast<int>(WorldPropKind::Trashcan)].Load(device, ctx, resolver.Resolve("models/trashcan.glb"));
    m_worldPropModels[static_cast<int>(WorldPropKind::Hvac)].Load(device, ctx, resolver.Resolve("models/hvac_unit.glb"));
    m_worldPropModels[static_cast<int>(WorldPropKind::PlanterBox)].Load(device, ctx, resolver.Resolve("models/planter_box.glb"));
    m_worldPropModels[static_cast<int>(WorldPropKind::PottedPlant)].Load(device, ctx, resolver.Resolve("models/potted_plant.glb"));
    m_worldPropModels[static_cast<int>(WorldPropKind::CafeSet)].Load(device, ctx, resolver.Resolve("models/cafe_set.glb"));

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
    int carCount = std::clamp(gp.cfg.trafficCount, 0, 48);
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
    int pedCount = std::clamp(gp.cfg.pedestrianCount, 0, 220);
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
        ped.pos = { sx, physics::GetSurfaceHeight(sx, sz, 0.0f), sz };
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

void CityWorld::UpdateAI(float dt, float totalTime, const GameplayState& gp, int activePlayers)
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

        // v4.0.0: Obey synchronized 3-color OKC traffic signals (stop cleanly before the stop bar on Red/Yellow!)
        bool redLightAhead = false;
        bool atStopBar = false;
        float fwdX = std::sin(car.yaw), fwdZ = std::cos(car.yaw);
        bool movingNS = (std::fabs(fwdZ) >= std::fabs(fwdX));
        for (const auto& sg : m_trafficSignals)
        {
            float relX = sg.pos.x - car.pos.x;
            float relZ = sg.pos.y - car.pos.z;
            float along = relX * fwdX + relZ * fwdZ;
            float lat   = std::fabs(relX * (-fwdZ) + relZ * fwdX);
            // Stop line is >=14.5m from intersection center (behind 26m crossing lanes); begin braking up to 38m ahead!
            if (along >= 14.5f && along < 38.0f && lat < 9.5f)
            {
                auto phase = GameplayState::GetTrafficSignalPhase(totalTime, sg.cycleOffset);
                bool green = movingNS ? (phase == GameplayState::SignalPhase::NSGreen)
                                      : (phase == GameplayState::SignalPhase::EWGreen);
                if (!green)
                {
                    redLightAhead = true;
                    if (along <= 16.0f) atStopBar = true;
                    break;
                }
            }
        }
        float targetSpeed = (obstacleAhead || redLightAhead) ? 0.0f : car.maxSpeed;
        float decel = obstacleAhead ? 20.0f : (redLightAhead ? 10.5f : 5.5f);
        float accel = 5.5f;
        if (atStopBar)
            car.currentSpeed = 0.0f;
        else if (car.currentSpeed < targetSpeed)
            car.currentSpeed = std::min(targetSpeed, car.currentSpeed + accel * dt);
        else
            car.currentSpeed = std::max(targetSpeed, car.currentSpeed - decel * dt);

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
    ocb.extraFlags = { mat.normalFlipY ? 1.0f : 0.0f, mat.surfaceType > 0 ? static_cast<float>(mat.surfaceType) : (mat.isGlass ? 1.0f : 0.0f), mat.alphaCutoff, mat.nightEmissive ? 1.0f : 0.0f };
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
    ID3D11Buffer* boneCB,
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
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.045f, 0.26f, 0.30f) * XMMatrixTranslation(0, 0.56f, 0.14f) * handWorld, metalMat, shadowPass);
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
    case ToolSlot::Shotgun:
    case ToolSlot::AssaultRifle:
    case ToolSlot::SniperRifle:
    case ToolSlot::RocketLauncher:
    {
        // v3.2.0: real artist-made PBR firearm GLB. handWorld already places the model's grip
        // center inside the closed right palm with the barrel (+Z of the GLB) along the aim ray.
        const int gi = static_cast<int>(tool) - static_cast<int>(ToolSlot::Pistol);
        if (gi >= 0 && gi < 5 && m_gunModels[gi].IsLoaded())
        {
            m_gunModels[gi].Draw(ctx, objectCB, boneCB, handWorld, fallbackWhite, shadowPass, false);
            break;
        }
        // Fallback only if the GLB failed to load: simple silhouette so the player is never empty-handed.
        PbrMaterial gunMat; gunMat.baseColorFactor = { 0.16f, 0.17f, 0.19f, 1.0f }; gunMat.metallicFactor = 0.8f; gunMat.roughnessFactor = 0.35f;
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.05f, 0.13f, 0.07f) * XMMatrixTranslation(0, 0.02f, -0.06f) * handWorld, gunMat, shadowPass);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.05f, 0.06f, 0.24f) * XMMatrixTranslation(0, 0.10f, 0.02f) * handWorld, gunMat, shadowPass);
        break;
    }
    default:
        break;
    }
}

void CityWorld::DrawTexturedQuad(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    ID3D11ShaderResourceView* texSRV,
    ID3D11ShaderResourceView* fallbackWhite,
    const XMMATRIX& world,
    const XMFLOAT4& color,
    float emissiveBoost) const
{
    if (!m_quadVB || !m_quadIB) return;
    ObjectCB ocb = {};
    XMStoreFloat4x4(&ocb.world, world);
    XMStoreFloat4x4(&ocb.normalMatrix, XMMatrixTranspose(XMMatrixInverse(nullptr, world)));
    ocb.baseColorFactor = color;
    ocb.pbrFactors = { 0.0f, 0.95f, 0.0f, 0.0f };
    ocb.texFlags = { texSRV ? 1.0f : 0.0f, 0.0f, 1.0f, emissiveBoost };
    ocb.extraFlags = { 0.0f, 7.0f, 0.0f, 0.0f }; // surfaceType 7 = SoftParticle / ContactShadow
    ctx->UpdateSubresource(objectCB, 0, nullptr, &ocb, 0, 0);
    ID3D11ShaderResourceView* srvs[3] = { texSRV ? texSRV : fallbackWhite, fallbackWhite, fallbackWhite };
    ctx->PSSetShaderResources(0, 3, srvs);
    UINT stride = sizeof(PbrVertex), offset = 0;
    ID3D11Buffer* vb = m_quadVB.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetIndexBuffer(m_quadIB.Get(), DXGI_FORMAT_R32_UINT, 0);
    ctx->DrawIndexed(6, 0, 0);
}

// v3.3.0: Per-viewport camera-cone (frustum) + distance culling for locked 60 FPS in 1P-4P split-screen!
static bool IsInViewCone(const CityWorld::CullContext& cc, const XMFLOAT3& pos, float maxDist, float nearBubbleOverride = -1.0f, float boundR = 0.0f)
{
    const float dx = pos.x - cc.camPos.x;
    const float dz = pos.z - cc.camPos.z;
    const float d2 = dx * dx + dz * dz;
    const float effMax = maxDist + boundR;
    if (d2 > effMax * effMax) return false;
    if (cc.cosHalfFov <= -0.99f) return true; // shadow cascades use radial distance only
    const float nb = (nearBubbleOverride >= 0.0f) ? nearBubbleOverride : cc.nearBubble;
    if (d2 <= (nb + boundR) * (nb + boundR)) return true;
    const float invD = 1.0f / std::sqrt(std::max(d2, 1e-4f));
    const float dotF = (dx * cc.camFwdXZ.x + dz * cc.camFwdXZ.y) * invD;
    return (dotF + boundR * invD) >= cc.cosHalfFov;
}

static bool VehicleBeyondCullDistance(const CityWorld::CullContext& cc, const XMFLOAT3& pos, bool shadowPass)
{
    if (shadowPass && cc.isFarShadow) return true; // skip cars in far shadow cascade for 60 FPS split-screen
    const int players = std::max(1, cc.activePlayers);
    float maxDist = (players >= 3) ? 105.0f : ((players == 2) ? 130.0f : 165.0f);
    if (shadowPass) maxDist = (players >= 2) ? 50.0f : 72.0f;
    return !IsInViewCone(cc, pos, maxDist, 14.0f);
}

void CityWorld::DrawDetailedVehicle(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    ID3D11Buffer* boneCB,
    ID3D11Buffer* carDamageCB,
    ID3D11ShaderResourceView* fallbackWhite,
    const XMFLOAT3& pos,
    float yaw,
    float wheelSpin,
    const XMFLOAT4& bodyColor,
    bool isPolice,
    float sirenPhase,
    bool shadowPass,
    bool transparentPass,
    VehicleKind kind,
    float speed,
    float steer,
    const WorldVehicle* veh,
    float doorAngleOverride) const
{
    float doorOpen = veh ? veh->driverDoorAngle : doorAngleOverride;
    if (isPolice) kind = VehicleKind::PoliceInterceptor;
    int modelIdx = std::clamp(static_cast<int>(kind), 0, 11);
    const GltfModel& mdl = m_carModels[modelIdx].IsLoaded() ? m_carModels[modelIdx] : m_carModels[0];

    // Real suspension pitch/roll + subtle road bounce!
    float roll  = veh ? veh->bodyRoll  : std::clamp(-steer * std::clamp(std::fabs(speed) / 22.0f, 0.0f, 1.0f) * 0.085f, -0.12f, 0.12f);
    float pitch = veh ? veh->bodyPitch : std::clamp(-speed * 0.0018f, -0.06f, 0.06f);
    // v3.2.0: spring-damper suspension roll/pitch/heave applied to chassis bones only; tires stay flush on asphalt!
    float roadBounce = veh ? veh->suspHeave : 0.0f;
    float flipRoll = veh ? veh->rollOver : 0.0f;

    // Upload live GPU exact-point-of-impact crumple deformation buffer (register b3)!
    if (carDamageCB)
    {
        CarDamageCB cd = {};
        if (veh && (veh->impactCount > 0 || veh->wrecked || veh->frontCrush > 0.08f || veh->bumperDetached))
        {
            int cnt = std::min(veh->impactCount, MAX_CAR_IMPACTS);
            for (int i = 0; i < cnt; ++i)
            {
                cd.impactPosRad[i]   = { veh->impacts[i].localPos.x, veh->impacts[i].localPos.y, veh->impacts[i].localPos.z, veh->impacts[i].radius };
                cd.impactDirDepth[i] = { veh->impacts[i].localDir.x, veh->impacts[i].localDir.y, veh->impacts[i].localDir.z, veh->impacts[i].depth };
            }
            if ((veh->frontCrush > 0.08f || veh->bumperDetached) && cnt < MAX_CAR_IMPACTS)
            {
                float crushDepth = std::clamp(std::max(veh->frontCrush, veh->bumperDetached ? 0.55f : 0.0f) * 0.42f, 0.06f, 0.42f);
                cd.impactPosRad[cnt]   = { 0.0f, 0.55f, veh->halfL * 0.92f, 1.18f };
                cd.impactDirDepth[cnt] = { 0.0f, -0.14f, -1.0f, crushDepth };
                ++cnt;
            }
            cd.damageFlags = { static_cast<float>(cnt), veh->wrecked ? 1.0f : 0.0f, veh->halfW, veh->halfL };
        }
        ctx->UpdateSubresource(carDamageCB, 0, nullptr, &cd, 0, 0);
    }

    // Root stays flat on the road (except rollover flip) so all 4 wheel bones sit flush on asphalt
    XMMATRIX base = XMMatrixRotationZ(flipRoll) * XMMatrixRotationY(yaw) * XMMatrixTranslation(pos.x, pos.y, pos.z);
    XMFLOAT4 tint = isPolice ? XMFLOAT4{ 1.0f, 1.0f, 1.0f, 1.0f } : bodyColor;
    if (transparentPass && !shadowPass && m_contactShadowSRV)
    {
        XMMATRIX shW = XMMatrixScaling(2.45f, 5.25f, 1.0f) * XMMatrixRotationX(1.570796f) * XMMatrixRotationY(yaw) * XMMatrixTranslation(pos.x, pos.y + 0.03f, pos.z);
        DrawTexturedQuad(ctx, objectCB, m_contactShadowSRV.Get(), fallbackWhite, shW, { 1.0f, 1.0f, 1.0f, 0.54f });
    }
    if (mdl.IsLoaded())
    {
        float rearSpin = veh ? veh->rearWheelSpin : wheelSpin;
        mdl.DrawVehicle(ctx, objectCB, boneCB, base, fallbackWhite, shadowPass, transparentPass, tint, wheelSpin, steer, doorOpen, rearSpin, roll, pitch, roadBounce);
    }

    // v3.4.0: Visible front-end crash damage (hanging/detached bumper & exposed radiator core)
    if (!transparentPass && veh && (veh->bumperDetached || veh->frontCrush > 0.25f))
    {
        PbrMaterial dmgTrim;
        dmgTrim.baseColorFactor = { 0.13f, 0.14f, 0.16f, 1.0f };
        dmgTrim.metallicFactor = 0.35f;
        dmgTrim.roughnessFactor = 0.68f;
        if (veh->frontCrush > 0.25f)
        {
            XMMATRIX radW = XMMatrixScaling(veh->halfW * 1.18f, 0.36f, 0.16f)
                * XMMatrixTranslation(0.0f, 0.56f + roadBounce, veh->halfL * 0.90f)
                * base;
            DrawUnitBox(ctx, objectCB, fallbackWhite, radW, dmgTrim, shadowPass);
        }
        if (veh->bumperDetached)
        {
            // Crooked, sagging front bumper hanging off the front-left corner
            PbrMaterial bumperMat;
            bumperMat.baseColorFactor = { tint.x * 0.45f + 0.08f, tint.y * 0.45f + 0.08f, tint.z * 0.45f + 0.08f, 1.0f };
            bumperMat.metallicFactor = 0.28f;
            bumperMat.roughnessFactor = 0.58f;
            XMMATRIX bumpW = XMMatrixScaling(veh->halfW * 1.82f, 0.22f, 0.24f)
                * XMMatrixRotationZ(-0.26f)
                * XMMatrixRotationY(0.22f)
                * XMMatrixTranslation(-0.18f, 0.26f + roadBounce, veh->halfL * 1.02f)
                * base;
            DrawUnitBox(ctx, objectCB, fallbackWhite, bumpW, bumperMat, shadowPass);
        }
    }

    // v3.5.0: Authentic Oklahoma License Plates (all vehicles) & OKLAHOMA CITY POLICE side livery (police cruisers)
    if (!transparentPass && !shadowPass && m_policeDecalSRV && m_plateQuadVB && m_quadIB)
    {
        auto drawDecalQuad = [&](ID3D11Buffer* vb, const XMMATRIX& worldM) {
            ObjectCB ocb = {};
            XMStoreFloat4x4(&ocb.world, worldM);
            XMMATRIX invT = XMMatrixTranspose(XMMatrixInverse(nullptr, worldM));
            XMStoreFloat4x4(&ocb.normalMatrix, invT);
            ocb.baseColorFactor = { 1.0f, 1.0f, 1.0f, 1.0f };
            ocb.pbrFactors      = { 0.12f, 0.26f, 0.0f, 0.0f };
            ocb.texFlags        = { 1.0f, 0.0f, 1.0f, 0.04f };
            ocb.extraFlags      = { 0.0f, 0.0f, 0.0f, 0.0f };
            ctx->UpdateSubresource(objectCB, 0, nullptr, &ocb, 0, 0);
            ID3D11ShaderResourceView* srvs[3] = { m_policeDecalSRV.Get(), fallbackWhite, fallbackWhite };
            ctx->PSSetShaderResources(0, 3, srvs);
            UINT stride = sizeof(PbrVertex), offset = 0;
            ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
            ctx->IASetIndexBuffer(m_quadIB.Get(), DXGI_FORMAT_R32_UINT, 0);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            ctx->DrawIndexed(6, 0, 0);
        };
        // Match UploadVehiclePalette suspension CG (y=0.48m) 1:1 so decals stay locked to chassis
        XMMATRIX bodySusp = XMMatrixTranslation(0.0f, -0.48f, 0.0f)
                          * XMMatrixRotationZ(roll)
                          * XMMatrixRotationX(pitch)
                          * XMMatrixTranslation(0.0f, 0.48f + roadBounce, 0.0f);
        XMMATRIX bodyWorld = bodySusp * base;

        // Per-VehicleKind measured GLB rear-bumper plate coordinates (1.5 cm outside actual rear surface)
        struct PlateMount { float y; float z; };
        static constexpr PlateMount kRearPlateMount[12] = {
            { 0.52f, -2.340f }, // 0: Sedan            (car_sedan.glb rearZ=-2.325)
            { 0.66f, -2.652f }, // 1: PickupTruck      (car_pickup.glb rearZ=-2.637)
            { 0.54f, -2.440f }, // 2: SUV              (car_suv.glb rearZ=-2.425)
            { 0.52f, -2.289f }, // 3: SportsCoupe      (car_concept.glb rearZ=-2.274)
            { 0.52f, -2.196f }, // 4: MuscleCar        (car_muscle.glb rearZ=-2.181)
            { 0.52f, -2.390f }, // 5: PoliceInterceptor(car_police.glb rearZ=-2.375)
            { 0.52f, -2.237f }, // 6: Hatchback        (car_hatchback.glb rearZ=-2.222)
            { 0.52f, -2.390f }, // 7: StationWagon     (car_wagon.glb rearZ=-2.375)
            { 0.52f, -2.540f }, // 8: DeliveryVan      (car_van.glb rearZ=-2.525)
            { 0.52f, -2.465f }, // 9: Minivan          (car_minivan.glb rearZ=-2.450)
            { 0.52f, -2.282f }, // 10: StreetCoupe     (car_streetcoupe.glb rearZ=-2.267)
            { 0.52f, -2.335f }, // 11: OffRoad4x4      (car_offroad.glb rearZ=-2.320)
        };
        const PlateMount& pm = kRearPlateMount[modelIdx];
        XMMATRIX rearPlate = XMMatrixScaling(0.42f, 0.21f, 1.0f) * XMMatrixTranslation(0.0f, pm.y, pm.z) * bodyWorld;
        drawDecalQuad(m_plateQuadVB.Get(), rearPlate);

        // OKC Police side badges hugged 1.8 cm off car_police.glb front doors (X=-0.866/+0.863, Z=[-0.275,+0.828])
        if (isPolice && m_policeSideQuadVB)
        {
            XMMATRIX leftDoorWorld = bodyWorld;
            if (doorOpen > 0.001f)
            {
                const XMFLOAT3 dh = mdl.GetDriverDoorPivot();
                XMMATRIX doorM = XMMatrixTranslation(-dh.x, -dh.y, -dh.z)
                               * XMMatrixRotationY(-doorOpen)
                               * XMMatrixTranslation(dh.x, dh.y, dh.z)
                               * bodySusp;
                leftDoorWorld = doorM * base;
            }
            XMMATRIX leftLivery  = XMMatrixScaling(1.04f, 0.30f, 1.0f) * XMMatrixRotationY( 1.570796f) * XMMatrixTranslation(-0.884f, 0.66f, 0.276f) * leftDoorWorld;
            XMMATRIX rightLivery = XMMatrixScaling(1.04f, 0.30f, 1.0f) * XMMatrixRotationY(-1.570796f) * XMMatrixTranslation( 0.881f, 0.66f, 0.276f) * bodyWorld;
            drawDecalQuad(m_policeSideQuadVB.Get(), leftLivery);
            drawDecalQuad(m_policeSideQuadVB.Get(), rightLivery);
        }
    }

    // Reset CarDamageCB to 0 immediately after drawing vehicle!
    if (carDamageCB)
    {
        CarDamageCB zeroCd = {};
        ctx->UpdateSubresource(carDamageCB, 0, nullptr, &zeroCd, 0, 0);
    }

    // v3.0.0 audit fix: the modeled LED lightbar on car_police.glb is the only roof lightbar.
    // The two extra untextured flashing boxes that used to sit on top of it are removed.
    (void)sirenPhase;
}

void CityWorld::Draw(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    ID3D11Buffer* boneCB,
    ID3D11Buffer* carDamageCB,
    ID3D11ShaderResourceView* fallbackWhite,
    const GameplayState& gp,
    int activePlayers,
    bool shadowPass,
    bool transparentPass,
    const CullContext* cullPtr)
{
    CullContext defaultCull;
    defaultCull.camPos = gp.players[0].pos;
    defaultCull.cosHalfFov = -1.0f;
    defaultCull.activePlayers = std::max(1, activePlayers);
    defaultCull.isShadowPass = shadowPass;
    defaultCull.isFarShadow = false;
    defaultCull.allowAlphaMaskShadows = true;
    const CullContext& cc = cullPtr ? *cullPtr : defaultCull;
    const int splitN = std::max(1, cc.activePlayers);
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
        ocb.extraFlags = { batch.material.normalFlipY ? 1.0f : 0.0f, batch.material.surfaceType > 0 ? static_cast<float>(batch.material.surfaceType) : (batch.material.isGlass ? 1.0f : 0.0f), batch.material.alphaCutoff, batch.material.nightEmissive ? 1.0f : 0.0f };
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
                float h = r.treeHeight;
                float shake = (r.shakeTimer > 0.0f) ? (std::sin(r.shakeTimer * 48.0f) * 0.09f * (r.shakeTimer / 0.38f)) : 0.0f;
                XMMATRIX tilt = XMMatrixRotationX(r.leanAngle + shake) * XMMatrixRotationY(r.fallYaw) * XMMatrixTranslation(r.pos.x, r.pos.y, r.pos.z);
                // v3.3.0: Per-viewport camera-cone + split-screen tree culling & near-only alpha-mask shadows
                float maxTreeDist = shadowPass ? (cc.isFarShadow ? 0.0f : (splitN >= 2 ? 48.0f : 65.0f)) : (splitN >= 3 ? 88.0f : (splitN == 2 ? 105.0f : 120.0f));
                if (maxTreeDist > 1.0f && IsInViewCone(cc, r.pos, maxTreeDist, 14.0f))
                {
                    WorldPropKind tk = ((r.seed & 1u) == 0u) ? WorldPropKind::TreeOak : WorldPropKind::TreePine;
                    const GltfModel& tMdl = m_worldPropModels[static_cast<int>(tk)];
                    if (tMdl.IsLoaded())
                    {
                        float sc = std::clamp(h / 7.2f, 0.72f, 1.38f);
                        XMMATRIX tw = XMMatrixScaling(sc, sc, sc) * tilt;
                        float d2 = (r.pos.x - cc.camPos.x) * (r.pos.x - cc.camPos.x) + (r.pos.z - cc.camPos.z) * (r.pos.z - cc.camPos.z);
                        bool useAlphaMask = shadowPass && cc.allowAlphaMaskShadows && !cc.isFarShadow && (d2 <= 42.0f * 42.0f);
                        tMdl.Draw(ctx, objectCB, boneCB, tw, fallbackWhite, shadowPass, false, { 1.0f, 1.0f, 1.0f, 1.0f }, nullptr, 0, useAlphaMask);
                    }
                }
            }
            else
            {
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.6f, 1.3f, 1.6f) * XMMatrixTranslation(r.pos.x, r.pos.y + 0.65f, r.pos.z), m_materials[static_cast<int>(StaticMatBucket::GoldAccent)], shadowPass);
            }
        }

        // v3.0: Real Poly Haven CC0 3D Street Props, Foliage & Rooftop HVACs (distance-culled for 60 FPS)
        for (const auto& wp : m_worldProps)
        {
            if (shadowPass && cc.isFarShadow) break; // skip street props in far shadow cascade
            const GltfModel& mdl = m_worldPropModels[static_cast<int>(wp.kind)];
            if (!mdl.IsLoaded()) continue;
            bool isTree = (wp.kind == WorldPropKind::TreeOak || wp.kind == WorldPropKind::TreePine);
            bool isBush = (wp.kind == WorldPropKind::Bush);
            float maxD = shadowPass
                ? (isTree ? (splitN >= 2 ? 48.0f : 72.0f) : (splitN >= 2 ? 24.0f : 36.0f))
                : (isTree ? (splitN >= 3 ? 95.0f : (splitN == 2 ? 125.0f : 165.0f))
                          : (isBush ? (splitN >= 3 ? 55.0f : (splitN == 2 ? 72.0f : 95.0f))
                                    : (splitN >= 3 ? 48.0f : (splitN == 2 ? 60.0f : 78.0f))));
            if (!IsInViewCone(cc, wp.pos, maxD, 12.0f)) continue;
            XMMATRIX tilt = XMMatrixIdentity();
            if (!isTree && wp.kind != WorldPropKind::Hvac)
            {
                for (const auto& kp : gp.knockedProps)
                {
                    if (physics::Dist2D(wp.pos, kp.pos) < 8.5f)
                    {
                        tilt = XMMatrixRotationX(kp.fallAngle) * XMMatrixTranslation(0.0f, 0.18f, 0.0f);
                        break;
                    }
                }
            }
            XMMATRIX w = XMMatrixScaling(wp.scale, wp.scale, wp.scale) * tilt * XMMatrixRotationY(wp.yaw) * XMMatrixTranslation(wp.pos.x, wp.pos.y, wp.pos.z);
            float d2p = (wp.pos.x - cc.camPos.x) * (wp.pos.x - cc.camPos.x) + (wp.pos.z - cc.camPos.z) * (wp.pos.z - cc.camPos.z);
            bool useAlphaMask = shadowPass && cc.allowAlphaMaskShadows && !cc.isFarShadow && (d2p <= 42.0f * 42.0f);
            mdl.Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, false, { 1.0f, 1.0f, 1.0f, 1.0f }, nullptr, 0, useAlphaMask);
        }

        // v4.0.0: Synchronized 3-Color Traffic Signal Emissive Lenses (Red / Yellow / Green)
        if (!shadowPass)
        {
            for (const auto& sg : m_trafficSignals)
            {
                XMFLOAT3 sgPos = { sg.pos.x, physics::GetTerrainHeight(sg.pos.x, sg.pos.y), sg.pos.y };
                if (!IsInViewCone(cc, sgPos, splitN >= 3 ? 85.0f : 125.0f, 16.0f)) continue;
                auto phase = GameplayState::GetTrafficSignalPhase(gp.worldSimTime, sg.cycleOffset);
                float armY = sgPos.y + 6.2f;
                auto drawSignalLens = [&](float lx, float lz, bool isNS) {
                    int activeIdx = 0; // 0=Red(top), 1=Yellow(mid), 2=Green(bot)
                    if (isNS)
                        activeIdx = (phase == GameplayState::SignalPhase::NSGreen) ? 2 : ((phase == GameplayState::SignalPhase::NSYellow) ? 1 : 0);
                    else
                        activeIdx = (phase == GameplayState::SignalPhase::EWGreen) ? 2 : ((phase == GameplayState::SignalPhase::EWYellow) ? 1 : 0);
                    PbrMaterial lensMat = m_materials[static_cast<int>(StaticMatBucket::LampGlow)];
                    lensMat.baseColorFactor = (activeIdx == 2) ? XMFLOAT4{ 0.12f, 0.96f, 0.36f, 1.0f }
                                            : ((activeIdx == 1) ? XMFLOAT4{ 1.0f, 0.82f, 0.12f, 1.0f }
                                                                : XMFLOAT4{ 1.0f, 0.14f, 0.12f, 1.0f });
                    lensMat.emissiveBoost = 2.4f;
                    float ly = armY - 0.28f - static_cast<float>(activeIdx) * 0.28f;
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.46f, 0.22f, 0.46f) * XMMatrixTranslation(lx, ly, lz), lensMat, false);
                };
                drawSignalLens(sg.pos.x + 4.5f, sg.pos.y + 13.5f, true);
                drawSignalLens(sg.pos.x - 4.5f, sg.pos.y - 13.5f, true);
                drawSignalLens(sg.pos.x + 13.5f, sg.pos.y + 4.5f, false);
                drawSignalLens(sg.pos.x - 13.5f, sg.pos.y - 4.5f, false);
            }
        }

        // v4.0.0: Destructible OKC Fire Hydrants & Pressurized Water Geyser Particle Columns!
        {
            const GltfModel& hydMdl = m_worldPropModels[static_cast<int>(WorldPropKind::Hydrant)];
            for (const auto& dh : gp.destructibleHydrants)
            {
                if (!IsInViewCone(cc, dh.pos, splitN >= 3 ? 52.0f : 78.0f, 10.0f)) continue;
                XMMATRIX hw = dh.broken
                    ? (XMMatrixRotationX(1.42f) * XMMatrixRotationY(dh.knockedYaw) * XMMatrixTranslation(dh.knockedPos.x, dh.knockedPos.y + 0.16f, dh.knockedPos.z))
                    : XMMatrixTranslation(dh.pos.x, dh.pos.y, dh.pos.z);
                if (hydMdl.IsLoaded())
                    hydMdl.Draw(ctx, objectCB, boneCB, hw, fallbackWhite, shadowPass, false, { 1.0f, 1.0f, 1.0f, 1.0f });
                else
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.36f, 0.82f, 0.36f) * XMMatrixTranslation(0, 0.41f, 0) * hw, m_materials[static_cast<int>(StaticMatBucket::RedAccent)], shadowPass);
            }
            if (!shadowPass && !gp.waterGeysers.empty())
            {
                PbrMaterial geyserMat = m_materials[static_cast<int>(StaticMatBucket::Water)];
                geyserMat.baseColorFactor = { 0.72f, 0.92f, 1.0f, 0.85f };
                geyserMat.emissiveBoost = 0.45f;
                for (const auto& wp : gp.waterGeysers)
                {
                    if (!IsInViewCone(cc, wp.pos, 75.0f, 12.0f)) continue;
                    float frac = std::clamp(wp.life / std::max(wp.maxLife, 0.01f), 0.0f, 1.0f);
                    float s = wp.size * (0.65f + 0.65f * (1.0f - frac));
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(s, s * 1.45f, s) * XMMatrixTranslation(wp.pos.x, wp.pos.y, wp.pos.z), geyserMat, false);
                }
            }
        }

        // Hidden Realistic Speckled Dinosaur Egg Nests (dino_egg.glb in twig nest ring!)
        for (const auto& eg : gp.eggs)
        {
            if (eg.collected) continue;
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.76f, 0.12f, 0.76f) * XMMatrixTranslation(eg.pos.x, eg.pos.y + 0.06f, eg.pos.z), m_materials[static_cast<int>(StaticMatBucket::Bark)], shadowPass);
            if (m_eggModel.IsLoaded())
            {
                XMMATRIX ew = XMMatrixScaling(0.52f, 0.52f, 0.52f) * XMMatrixTranslation(eg.pos.x, eg.pos.y + 0.08f, eg.pos.z);
                m_eggModel.Draw(ctx, objectCB, boneCB, ew, fallbackWhite, shadowPass, false, { 1, 1, 1, 1 });
            }
            else
            {
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.55f, 0.78f, 0.55f) * XMMatrixTranslation(eg.pos.x, eg.pos.y + 0.45f, eg.pos.z), m_materials[static_cast<int>(StaticMatBucket::ArenaStone)], shadowPass);
            }
        }

        // Buildable Player House Plot (stages 0..3)
        int hLvl = gp.players[0].houseLevel;
        XMFLOAT3 hp = gp.housePlotPos;
        float hpy = physics::GetTerrainHeight(hp.x, hp.z);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(10.0f, 0.2f, 10.0f) * XMMatrixTranslation(hp.x, hpy + 0.1f, hp.z), m_materials[static_cast<int>(StaticMatBucket::Concrete)], shadowPass);
        if (hLvl >= 1)
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(8.0f, 3.6f, 8.0f) * XMMatrixTranslation(hp.x, hpy + 1.9f, hp.z), m_materials[static_cast<int>(StaticMatBucket::Brick)], shadowPass);
        if (hLvl >= 2)
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(9.0f, 0.9f, 9.0f) * XMMatrixTranslation(hp.x, hpy + 4.1f, hp.z), m_materials[static_cast<int>(StaticMatBucket::Bark)], shadowPass);
        if (hLvl >= 3)
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(6.0f, 3.2f, 6.0f) * XMMatrixTranslation(hp.x, hpy + 6.0f, hp.z), m_materials[static_cast<int>(StaticMatBucket::GoldAccent)], shadowPass);
    }

    // 3. Detailed Multi-Part Drivable, Parked & Traffic Vehicles (from gp.vehicles!)
    if (!transparentPass)
    {
        for (const auto& v : gp.vehicles)
        {
            if (VehicleBeyondCullDistance(cc, v.pos, shadowPass)) continue;
            DrawDetailedVehicle(ctx, objectCB, boneCB, carDamageCB, fallbackWhite, v.pos, v.yaw, v.wheelSpin, v.tint, v.isPolice, v.sirenPhase, shadowPass, false, v.kind, v.speed, v.steerAngle, &v);
        }
        // Persistent dark rubber drift/brake skidmarks on asphalt!
        if (!shadowPass && !gp.skidMarks.empty())
        {
            PbrMaterial skidMat; skidMat.baseColorFactor = { 0.05f, 0.05f, 0.055f, 1.0f }; skidMat.roughnessFactor = 0.85f;
            for (const auto& sk : gp.skidMarks)
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.30f, 0.02f, sk.length) * XMMatrixRotationY(sk.yaw) * XMMatrixTranslation(sk.pos.x, sk.pos.y, sk.pos.z), skidMat, false);
        }
        // Bright Gold Career GPS World Beacon Beam at active story stage waypoint!
        if (!shadowPass)
        {
            if (const CareerStageDef* st = gp.GetActiveCareerStage())
            {
                PbrMaterial beaconMat; beaconMat.baseColorFactor = { 1.0f, 0.84f, 0.22f, 1.0f }; beaconMat.emissiveBoost = 2.8f;
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.45f, 48.0f, 0.45f) * XMMatrixTranslation(st->markerPos.x, 24.0f, st->markerPos.z), beaconMat, false);
            }
        }
        // Buyable House Yard Signs (Bright Gold = FOR SALE, Emerald = OWNED!)
        for (const auto& h : gp.houses)
        {
            PbrMaterial signM; signM.baseColorFactor = (h.ownerPlayerIdx < 0) ? XMFLOAT4{ 0.98f, 0.80f, 0.14f, 1.0f } : XMFLOAT4{ 0.18f, 0.92f, 0.42f, 1.0f };
            signM.emissiveBoost = 0.55f;
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.14f, 1.4f, 0.14f) * XMMatrixTranslation(h.pos.x - 5.2f, 0.7f, h.pos.z + 8.5f), m_materials[static_cast<int>(StaticMatBucket::LampPole)], shadowPass);
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.5f, 0.85f, 0.12f) * XMMatrixTranslation(h.pos.x - 5.2f, 1.45f, h.pos.z + 8.5f), signM, false);
        }
        // Active OKC Dino Race Glowing 3D Checkpoint Gate!
        if (gp.race.active && !gp.race.checkpoints.empty())
        {
            int cpIdx = std::clamp(gp.race.playerCheckpoint[0], 0, static_cast<int>(gp.race.checkpoints.size()) - 1);
            XMFLOAT3 cp = gp.race.checkpoints[cpIdx];
            PbrMaterial cpMat; cpMat.baseColorFactor = { 0.18f, 0.94f, 1.0f, 1.0f }; cpMat.emissiveBoost = 2.4f;
            PbrMaterial cpGold; cpGold.baseColorFactor = { 1.0f, 0.82f, 0.16f, 1.0f }; cpGold.emissiveBoost = 2.0f;
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.85f, 10.0f, 0.85f) * XMMatrixTranslation(cp.x - 8.5f, 5.0f, cp.z), cpMat, false);
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.85f, 10.0f, 0.85f) * XMMatrixTranslation(cp.x + 8.5f, 5.0f, cp.z), cpMat, false);
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(18.0f, 1.1f, 0.95f) * XMMatrixTranslation(cp.x, 9.8f, cp.z), cpGold, false);
        }
        for (const auto& wl : gp.woodLogPickups)
        {
            if (wl.collected) continue;
            const auto& m = m_materials[static_cast<int>(wl.isOre ? StaticMatBucket::GoldAccent : StaticMatBucket::Bark)];
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(wl.isOre ? 0.55f : 0.34f, wl.isOre ? 0.45f : 0.34f, wl.isOre ? 0.55f : 1.35f) * XMMatrixRotationY(wl.yaw) * XMMatrixTranslation(wl.pos.x, wl.pos.y, wl.pos.z), m, shadowPass);
        }
        PbrMaterial brassMat; brassMat.baseColorFactor = { 0.92f, 0.76f, 0.28f, 1.0f }; brassMat.metallicFactor = 0.85f; brassMat.roughnessFactor = 0.25f;
        // v4.4.0 Animal Control containment: rigged officers with tranquilizer rifles, heavy steel cage, multi-part helicopter airlift
        if (gp.containment.active)
        {
            const auto& c = gp.containment;
            float gy = physics::GetSurfaceHeight(c.pos.x, c.pos.z, c.pos.y);
            PbrMaterial metal;     metal.baseColorFactor = { 0.28f, 0.31f, 0.35f, 1.0f }; metal.metallicFactor = 0.85f; metal.roughnessFactor = 0.36f;
            PbrMaterial dark;      dark.baseColorFactor  = { 0.08f, 0.09f, 0.11f, 1.0f }; dark.metallicFactor  = 0.65f; dark.roughnessFactor  = 0.42f;
            PbrMaterial heliBody;  heliBody.baseColorFactor = { 0.11f, 0.16f, 0.24f, 1.0f }; heliBody.metallicFactor = 0.55f; heliBody.roughnessFactor = 0.32f;
            PbrMaterial heliTrim;  heliTrim.baseColorFactor = { 0.88f, 0.72f, 0.14f, 1.0f }; heliTrim.metallicFactor = 0.35f; heliTrim.roughnessFactor = 0.38f;
            PbrMaterial glassMat;  glassMat.baseColorFactor = { 0.06f, 0.12f, 0.18f, 0.88f }; glassMat.metallicFactor = 0.90f; glassMat.roughnessFactor = 0.08f;
            PbrMaterial redNav;    redNav.baseColorFactor   = { 1.00f, 0.15f, 0.12f, 1.0f }; redNav.emissiveBoost = 2.8f;
            PbrMaterial greenNav;  greenNav.baseColorFactor = { 0.12f, 1.00f, 0.28f, 1.0f }; greenNav.emissiveBoost = 2.8f;
            PbrMaterial strobeNav; strobeNav.baseColorFactor = { 1.00f, 0.98f, 0.92f, 1.0f }; strobeNav.emissiveBoost = (std::fmod(c.timer, 0.9f) < 0.14f) ? 3.5f : 0.2f;

            // Rigged Animal Control / OKCPD containment officers (standing aiming tranq rifles, or downed cleanly when knocked out)
            int standing = std::max(0, c.responders - c.respondersDown);
            const bool useOfficer = m_citizenModels[5].IsLoaded();
            GltfModel& acModel = useOfficer ? m_citizenModels[5] : m_playerModel;
            if (acModel.IsLoaded())
            {
                for (int r = 0; r < c.responders && r < 4; ++r)
                {
                    const XMFLOAT3& rp = c.responderPos[r];
                    float ry = physics::GetSurfaceHeight(rp.x, rp.z, 0.0f);
                    float yawToDino = std::atan2(c.pos.x - rp.x, c.pos.z - rp.z);
                    bool isDown = (r >= standing);
                    int animIdx = useOfficer
                        ? (isDown ? m_citizenIdle[5] : ((c.phase == 0 && m_citizenRun[5] >= 0) ? m_citizenRun[5] : m_citizenIdle[5]))
                        : ((c.phase == 0 && m_playerRun >= 0) ? m_playerRun : (m_playerIdle >= 0 ? m_playerIdle : 0));
                    acModel.UpdateAnimation(animIdx >= 0 ? animIdx : 0, isDown ? 0.0f : (c.timer * 1.15f + r * 0.4f));
                    if (!isDown && c.phase >= 1)
                    {
                        UpperBodyPose aimPose; aimPose.active = true;
                        aimPose.armREuler     = { 1.28f,  0.10f,  0.05f };
                        aimPose.foreArmREuler = { 0.22f,  0.00f,  0.00f };
                        aimPose.armLEuler     = { 1.18f,  0.28f,  0.04f };
                        aimPose.foreArmLEuler = { 0.36f,  0.00f,  0.00f };
                        acModel.ApplyUpperBodyPose(aimPose);
                    }
                    XMMATRIX rw = isDown
                        ? (XMMatrixRotationX(1.52f) * XMMatrixRotationY(yawToDino + 0.6f) * XMMatrixTranslation(rp.x, ry + 0.24f, rp.z))
                        : (XMMatrixRotationY(yawToDino) * XMMatrixTranslation(rp.x, ry, rp.z));
                    HumanAppearance ha = MakePedAppearance(static_cast<size_t>(r) + 12, { 1, 1, 1, 1 });
                    ha.jacket = { 0.14f, 0.24f, 0.42f, 1.0f };
                    ha.pants  = { 0.10f, 0.14f, 0.24f, 1.0f };
                    acModel.Draw(ctx, objectCB, boneCB, rw, fallbackWhite, shadowPass, transparentPass, { 1, 1, 1, 1 }, useOfficer ? nullptr : &ha);
                    // Tranquilizer rifle held in aiming stance
                    if (!isDown && !transparentPass && m_gunModels[1].IsLoaded())
                    {
                        XMMATRIX gunW = XMMatrixScaling(0.85f, 0.85f, 0.85f) * XMMatrixTranslation(0.18f, 1.34f, 0.46f) * XMMatrixRotationY(yawToDino) * XMMatrixTranslation(rp.x, ry, rp.z);
                        m_gunModels[1].Draw(ctx, objectCB, boneCB, gunW, fallbackWhite, shadowPass, false, { 0.30f, 0.34f, 0.38f, 1.0f });
                    }
                }
            }

            // Heavy steel containment cage (corner frame, roof/floor deck, reinforced vertical & horizontal bars)
            if (c.phase >= 2)
            {
                float lift = (c.phase == 3) ? c.boxLift : 0.0f;
                float cy = gy + lift;
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(6.4f, 0.22f, 3.4f) * XMMatrixTranslation(c.pos.x, cy + 0.11f, c.pos.z), metal, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(6.4f, 0.22f, 3.4f) * XMMatrixTranslation(c.pos.x, cy + 3.49f, c.pos.z), metal, shadowPass);
                for (float sx : { -3.1f, 3.1f })
                    for (float sz : { -1.6f, 1.6f })
                        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.22f, 3.6f, 0.22f) * XMMatrixTranslation(c.pos.x + sx, cy + 1.8f, c.pos.z + sz), metal, shadowPass);
                for (int bar = -2; bar <= 2; ++bar)
                {
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.10f, 3.3f, 0.10f) * XMMatrixTranslation(c.pos.x + bar * 1.1f, cy + 1.8f, c.pos.z + 1.62f), dark, false);
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.10f, 3.3f, 0.10f) * XMMatrixTranslation(c.pos.x + bar * 1.1f, cy + 1.8f, c.pos.z - 1.62f), dark, false);
                }
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(6.4f, 0.14f, 0.12f) * XMMatrixTranslation(c.pos.x, cy + 1.8f, c.pos.z + 1.66f), heliTrim, false);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(6.4f, 0.14f, 0.12f) * XMMatrixTranslation(c.pos.x, cy + 1.8f, c.pos.z - 1.66f), heliTrim, false);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.12f, 0.14f, 3.4f) * XMMatrixTranslation(c.pos.x + 3.16f, cy + 1.8f, c.pos.z), heliTrim, false);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.12f, 0.14f, 3.4f) * XMMatrixTranslation(c.pos.x - 3.16f, cy + 1.8f, c.pos.z), heliTrim, false);
            }

            // Multi-part Animal Control / OKCPD utility helicopter (tapered fuselage, cockpit glass, tail boom, fin, rotors, skids, nav lights, sling cable)
            if (c.phase >= 0)
            {
                float hy = gy + c.heliY + ((c.phase == 3) ? c.boxLift * 0.4f : 0.0f);
                float hYaw = std::sin(c.timer * 0.35f) * 0.18f;
                float hPitch = (c.phase == 0) ? -0.10f : 0.02f;
                XMMATRIX hBase = XMMatrixRotationX(hPitch) * XMMatrixRotationY(hYaw) * XMMatrixTranslation(c.pos.x, hy, c.pos.z);
                // Main cabin fuselage + tapered nose + upper turbine cowling + gold OKC stripe
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(2.10f, 1.55f, 4.40f) * hBase, heliBody, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.78f, 1.12f, 1.45f) * XMMatrixTranslation(0.0f, -0.16f, 2.65f) * hBase, heliBody, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.25f, 0.62f, 2.60f) * XMMatrixTranslation(0.0f, 0.96f, -0.25f) * hBase, dark, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(2.16f, 0.22f, 4.20f) * XMMatrixTranslation(0.0f, -0.15f, -0.05f) * hBase, heliTrim, false);
                // Wrap-around dark tinted cockpit glass canopy
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.86f, 0.88f, 1.65f) * XMMatrixTranslation(0.0f, 0.22f, 2.15f) * hBase, glassMat, false);
                // Slim tapered tail boom + horizontal stabilizer + vertical tail fin + spinning tail rotor
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.48f, 0.56f, 4.80f) * XMMatrixTranslation(0.0f, 0.28f, -4.40f) * hBase, heliBody, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.90f, 0.10f, 0.55f) * XMMatrixTranslation(0.0f, 0.30f, -5.60f) * hBase, heliTrim, false);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.14f, 1.75f, 0.95f) * XMMatrixTranslation(0.0f, 0.92f, -6.55f) * hBase, heliBody, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.08f, 1.65f, 0.16f) * XMMatrixRotationX(c.timer * 28.0f) * XMMatrixTranslation(0.24f, 1.10f, -6.65f) * hBase, dark, false);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.08f, 0.16f, 1.65f) * XMMatrixRotationX(c.timer * 28.0f) * XMMatrixTranslation(0.24f, 1.10f, -6.65f) * hBase, dark, false);
                // Twin landing skids & 4 vertical struts
                for (float sx : { -1.18f, 1.18f })
                {
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.12f, 0.12f, 4.60f) * XMMatrixTranslation(sx, -1.35f, 0.25f) * hBase, dark, false);
                    for (float sz : { -1.15f, 1.35f })
                        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.10f, 0.72f, 0.10f) * XMMatrixTranslation(sx * 0.88f, -1.00f, sz) * hBase, dark, false);
                }
                // Main rotor mast + hub + spinning 4-blade main rotor
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.26f, 0.75f, 0.26f) * XMMatrixTranslation(0.0f, 1.48f, -0.10f) * hBase, metal, false);
                XMMATRIX rotorSpin = XMMatrixRotationY(c.timer * 20.0f) * XMMatrixTranslation(0.0f, 1.84f, -0.10f) * hBase;
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(10.6f, 0.06f, 0.34f) * rotorSpin, dark, false);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.34f, 0.06f, 10.6f) * rotorSpin, dark, false);
                // Navigation lights (red port, green starboard, flashing white tail strobe)
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.16f, 0.16f, 0.16f) * XMMatrixTranslation(-1.12f, -0.05f, 1.60f) * hBase, redNav, false);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.16f, 0.16f, 0.16f) * XMMatrixTranslation( 1.12f, -0.05f, 1.60f) * hBase, greenNav, false);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.18f, 0.18f, 0.18f) * XMMatrixTranslation( 0.00f,  1.86f, -6.55f) * hBase, strobeNav, false);
                // Heavy steel sling cable from belly winch down to containment cage during airlift
                if (c.phase == 3)
                {
                    float cableTop = hy - 1.25f;
                    float cableBot = gy + 3.55f + c.boxLift;
                    float cableLen = std::max(0.5f, cableTop - cableBot);
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.10f, cableLen, 0.10f) * XMMatrixTranslation(c.pos.x, (cableTop + cableBot) * 0.5f, c.pos.z), dark, false);
                }
            }
        }
        for (const auto& sc : gp.shellCasings)
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.05f, 0.05f, 0.14f) * XMMatrixRotationY(sc.rot) * XMMatrixTranslation(sc.pos.x, sc.pos.y, sc.pos.z), brassMat, false);
        PbrMaterial medBox;   medBox.baseColorFactor   = { 0.96f, 0.98f, 0.98f, 1.0f }; medBox.emissiveBoost = 0.35f;
        PbrMaterial medCross; medCross.baseColorFactor = { 0.12f, 0.90f, 0.36f, 1.0f }; medCross.emissiveBoost = 1.6f;
        for (const auto& mk : gp.medkitPickups)
        {
            if (mk.collected) continue;
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.75f, 0.48f, 0.55f) * XMMatrixTranslation(mk.pos.x, 0.45f, mk.pos.z), medBox, shadowPass);
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.38f, 0.12f, 0.58f) * XMMatrixTranslation(mk.pos.x, 0.48f, mk.pos.z), medCross, false);
            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.12f, 0.34f, 0.58f) * XMMatrixTranslation(mk.pos.x, 0.48f, mk.pos.z), medCross, false);
        }
    }

    // 4. GTA 5 Interactive Pedestrians (walk, flee, fight-back, KO pose!)
    // v3.3.0: Skip during transparent pass & far shadow cascade; cull per viewport camera cone & cap skinned peds for 60 FPS split-screen!
    if (!transparentPass && !(shadowPass && cc.isFarShadow) && (m_playerModel.IsLoaded() || m_citizenModels[0].IsLoaded()))
    {
        const float pedMaxD = shadowPass
            ? (splitN >= 2 ? 30.0f : 42.0f)
            : (splitN >= 3 ? 56.0f : (splitN == 2 ? 70.0f : 88.0f));
        const int maxSkinnedPeds = shadowPass ? (splitN >= 2 ? 12 : 20) : (splitN >= 3 ? 28 : (splitN == 2 ? 36 : 48));
        int drawnPeds = 0;
        for (size_t pedIdx = 0; pedIdx < gp.pedestrians.size(); ++pedIdx)
        {
            if (drawnPeds >= maxSkinnedPeds) break;
            const auto& ped = gp.pedestrians[pedIdx];
            if (ped.eatenTimer > 0.0f) continue; // v4.4.0 eaten by a carnivore
            if (!IsInViewCone(cc, ped.pos, pedMaxD, 10.0f)) continue;
            ++drawnPeds;
            // v4.2.0: sidewalk crowd picks one of the 5 civilian Rocketbox models; soldier.glb is the fallback.
            const int citizenIdx = static_cast<int>(pedIdx % 5);
            const bool useCitizen = m_citizenModels[citizenIdx].IsLoaded();
            GltfModel& pedModel = useCitizen ? m_citizenModels[citizenIdx] : m_playerModel;
            if (!pedModel.IsLoaded()) continue;
            const bool fleeing = (ped.state == PedState::Flee || ped.state == PedState::Fight);
            int pAnim;
            if (useCitizen)
                pAnim = fleeing ? (m_citizenRun[citizenIdx] >= 0 ? m_citizenRun[citizenIdx] : m_citizenWalk[citizenIdx])
                                : (m_citizenWalk[citizenIdx] >= 0 ? m_citizenWalk[citizenIdx] : m_citizenIdle[citizenIdx]);
            else
                pAnim = fleeing ? (m_playerRun >= 0 ? m_playerRun : m_playerWalk) : (m_playerWalk >= 0 ? m_playerWalk : 0);
            pedModel.UpdateAnimation(pAnim >= 0 ? pAnim : 0, ped.animTime);
            // Lifelike seeded per-NPC ambient routine (phone check, window-shopping, gesturing, breathing, look-at-threat!)
            if (ped.state != PedState::KnockedOut && ped.state != PedState::KnockedDown)
            {
                UpperBodyPose np; np.active = true;
                // v3.2.0: Per-NPC varied gait hip sway & relaxed/brisk posture
                np.spineEuler = { ped.gaitPosture, std::sin(ped.animTime * 6.28318f) * ped.gaitHipSway, std::cos(ped.animTime * 6.28318f) * ped.gaitHipSway * 0.65f };
                float seed = static_cast<float>(pedIdx) * 1.618f;
                float cyc = std::fmod((gp.lastTimeOfDay * 3600.0f) * 0.18f + seed * 3.1f, 4.0f);
                int rMode = static_cast<int>(cyc);
                float env = std::sin(std::clamp(cyc - static_cast<float>(rMode), 0.0f, 1.0f) * 3.14159f);
                np.chestEuler = { 0.03f * std::sin((gp.lastTimeOfDay * 3600.0f) * 2.2f + seed), 0.06f * std::sin((gp.lastTimeOfDay * 3600.0f) * 1.1f + seed), 0.0f };
                if (ped.state == PedState::Flee)
                {
                    np.armREuler = { 1.10f, 0.0f, 0.55f }; np.armLEuler = { 1.10f, 0.0f, 0.55f };
                    np.foreArmREuler = { 0.85f, 0.0f, 0.0f }; np.foreArmLEuler = { 0.85f, 0.0f, 0.0f };
                    np.headEuler = { -0.10f, 0.45f * std::sin((gp.lastTimeOfDay * 3600.0f) * 6.0f + seed), 0.0f };
                }
                else if (ped.state == PedState::RecordPhone)
                {
                    // v4.0.0: Holding up smartphone to film nearby dinosaur!
                    np.headEuler = { -0.12f, 0.0f, 0.0f };
                    np.armREuler = { 1.18f, -0.15f, 0.08f };
                    np.foreArmREuler = { 0.85f, 0.0f, 0.0f };
                }
                else if (rMode == 0) // Checking phone
                {
                    np.headEuler = { 0.32f * env, 0.08f * env, 0.0f };
                    np.armREuler = { 0.55f * env, -0.18f * env, 0.0f };
                    np.foreArmREuler = { 0.95f * env, 0.0f, 0.0f };
                }
                else if (rMode == 1) // Looking around / window-shopping storefronts
                {
                    np.headEuler = { -0.05f * env, 0.52f * std::sin((gp.lastTimeOfDay * 3600.0f) * 1.4f + seed) * env, 0.0f };
                    np.chestEuler.y += 0.18f * std::sin((gp.lastTimeOfDay * 3600.0f) * 1.4f + seed) * env;
                }
                else if (rMode == 2) // Chatting / gesturing
                {
                    np.armREuler = { 0.45f * env + 0.18f * std::sin((gp.lastTimeOfDay * 3600.0f) * 4.5f + seed) * env, 0.0f, 0.15f * env };
                    np.foreArmREuler = { 0.65f * env, 0.0f, 0.0f };
                    np.armLEuler = { 0.30f * env + 0.15f * std::cos((gp.lastTimeOfDay * 3600.0f) * 4.2f + seed) * env, 0.0f, -0.12f * env };
                }
                // v4.3.0: Unmistakable visible hit-flinch / head-snap / torso-recoil on ALL pedestrians!
                if (ped.hitReactTimer > 0.0f)
                {
                    float fl = std::sin(std::clamp(ped.hitReactTimer / 0.45f, 0.0f, 1.0f) * 3.14159f);
                    float d = ped.hitReactDir;
                    np.spineEuler = { -0.04f * fl, 0.20f * d * fl, -0.08f * d * fl }; // keep hips/legs upright & planted!
                    np.chestEuler = { -0.22f * fl, 0.34f * d * fl, -0.14f * d * fl }; // crisp ~12.5 deg upper-chest recoil
                    np.headEuler  = { -0.34f * fl, 0.48f * d * fl,  0.18f * d * fl }; // sharp head snap
                    np.armREuler  = { 0.78f * fl,  0.14f * fl, 0.30f * fl };
                    np.armLEuler  = { 0.78f * fl,  0.14f * fl, 0.30f * fl };
                    np.foreArmREuler = { 1.15f * fl, 0.0f, 0.0f };
                    np.foreArmLEuler = { 1.15f * fl, 0.0f, 0.0f };
                }
                pedModel.ApplyUpperBodyPose(np);
            }
            float fallP = (ped.state == PedState::KnockedOut) ? 1.52f : ((ped.state == PedState::KnockedDown) ? ped.knockPitch : 0.0f);
            float fallR = (ped.state == PedState::KnockedDown && ped.ragdoll.active) ? ped.ragdoll.torsoRoll : 0.0f;
            // v4.4.0: Prone body-thickness lift (+0.24m) so knocked-down & KO'd NPCs lie cleanly ON TOP of asphalt (never half-buried!)
            float proneLift = std::clamp(fallP / 1.52f, 0.0f, 1.0f) * 0.24f;
            float pelvY = (ped.state == PedState::KnockedDown && ped.ragdoll.active) ? std::max(ped.ragdoll.pelvisY, proneLift) : proneLift;
            if (ped.state == PedState::KnockedDown && ped.ragdoll.active)
            {
                UpperBodyPose rdp; rdp.active = true;
                rdp.armLEuler = { ped.ragdoll.armLAngle, 0.0f, -0.45f };
                rdp.armREuler = { ped.ragdoll.armRAngle, 0.0f,  0.45f };
                pedModel.ApplyUpperBodyPose(rdp);
            }
            XMMATRIX ko = (fallP > 0.01f) ? (XMMatrixRotationZ(fallR) * XMMatrixRotationX(fallP) * XMMatrixTranslation(0, pelvY, 0)) : XMMatrixIdentity();
            // v4.5.0: Normalize every NPC strictly within real-world 1.73-1.85 m height across all model & body-type combinations
            static const float kBodySX[6]      = { 1.00f, 0.98f, 0.93f, 0.99f, 1.06f, 1.08f };
            static const float kNpcTargetH[6]  = { 1.78f, 1.84f, 1.74f, 1.76f, 1.81f, 1.80f };
            static const float kBodySZ[6]      = { 1.00f, 0.98f, 0.93f, 0.99f, 1.04f, 1.06f };
            int body = static_cast<int>(pedIdx) % 6;
            float pedNativeH = std::max(pedModel.GetHeight(), 1.0f);
            float npcScaleY  = std::clamp(kNpcTargetH[body] / pedNativeH, 0.92f, 1.08f);
            XMMATRIX bodyScale = XMMatrixScaling(kBodySX[body], npcScaleY, kBodySZ[body]);
            XMMATRIX w = ko * bodyScale * XMMatrixRotationY(ped.yaw) * XMMatrixTranslation(ped.pos.x, ped.pos.y, ped.pos.z);
            HumanAppearance pa = MakePedAppearance(pedIdx, { 1, 1, 1, 1 });
            if (ped.celebCustomColors)
            {
                pa.skin = ped.celebSkin; pa.hair = ped.celebHair;
                pa.jacket = ped.celebJacket; pa.pants = ped.celebPants; pa.shoes = ped.celebShoes;
            }
            XMFLOAT4 pTint = (ped.hitFlashTimer > 0.0f) ? XMFLOAT4{ 1.4f, 0.65f, 0.65f, 1.0f } : XMFLOAT4{ 1, 1, 1, 1 };
            pedModel.Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, pTint, useCitizen ? nullptr : &pa);
            // v3.0.0 audit fix: no untextured box hats; the sculpted Ready Player Me hair/head shows cleanly.
        }
    }

    // 4a. Flying Building Debris Chunks & Building Damage Sites + Construction Repair Crews
    if (!transparentPass)
    {
        // v3.4.0: Breakable median bushes (shatter into leaves on car impact with zero snagging!)
        if (!shadowPass && m_worldPropModels[static_cast<int>(WorldPropKind::Bush)].IsLoaded())
        {
            for (const auto& bush : gp.breakableBushes)
            {
                if (bush.broken) continue;
                if (!IsInViewCone(cc, bush.pos, 130.0f, 1.8f)) continue;
                XMMATRIX bw = XMMatrixScaling(bush.scale, bush.scale, bush.scale) * XMMatrixTranslation(bush.pos.x, bush.pos.y, bush.pos.z);
                m_worldPropModels[static_cast<int>(WorldPropKind::Bush)].Draw(ctx, objectCB, boneCB, bw, fallbackWhite, false, false, { 1, 1, 1, 1 });
            }
        }
        for (const auto& ch : gp.debris)
        {
            PbrMaterial mat = m_materials[static_cast<int>(ch.isBrick ? StaticMatBucket::Brick : StaticMatBucket::Concrete)];
            if (ch.isLeaf)
            {
                mat.baseColorFactor = { 0.16f + 0.08f * std::fabs(std::sin(ch.rot * 2.3f)), 0.48f + 0.16f * std::fabs(std::cos(ch.rot * 3.1f)), 0.14f, 1.0f };
                mat.roughnessFactor = 0.72f;
                float sx = ch.size * 1.15f, sy = ch.size * 0.16f, sz = ch.size * 0.85f;
                XMMATRIX w = XMMatrixScaling(sx, sy, sz) * XMMatrixRotationRollPitchYaw(ch.rot * 1.4f, ch.rot * 2.1f, ch.rot * 0.9f) * XMMatrixTranslation(ch.pos.x, ch.pos.y, ch.pos.z);
                DrawUnitBox(ctx, objectCB, fallbackWhite, w, mat, shadowPass);
            }
            else
            {
                float shade = 0.42f + 0.22f * std::fabs(std::sin(ch.rot * 3.7f));
                mat.baseColorFactor = { mat.baseColorFactor.x * shade, mat.baseColorFactor.y * shade, mat.baseColorFactor.z * shade, 1.0f };
                mat.roughnessFactor = 0.94f;
                float sx = ch.size * (0.75f + 0.55f * std::fabs(std::cos(ch.rot * 2.1f)));
                float sy = ch.size * (0.42f + 0.36f * std::fabs(std::sin(ch.rot * 4.3f)));
                float sz = ch.size * (0.70f + 0.60f * std::fabs(std::sin(ch.rot * 1.7f)));
                XMMATRIX w = XMMatrixScaling(sx, sy, sz) * XMMatrixRotationRollPitchYaw(ch.rot * 0.65f, ch.rot, ch.rot * 0.40f) * XMMatrixTranslation(ch.pos.x, ch.pos.y, ch.pos.z);
                DrawUnitBox(ctx, objectCB, fallbackWhite, w, mat, shadowPass);
            }
        }

        PbrMaterial crackMat;
        crackMat.baseColorFactor = { 0.16f, 0.14f, 0.13f, 1.0f };
        crackMat.roughnessFactor = 0.96f;

        PbrMaterial coneMat;
        coneMat.baseColorFactor = { 0.98f, 0.42f, 0.06f, 1.0f };
        coneMat.roughnessFactor = 0.55f;

        for (const auto& ds : gp.damageSites)
        {
            if (ds.damage <= 0.01f) continue;
            float dmgScale = std::clamp(ds.damage, 0.15f, 1.0f);
            float yaw = std::atan2(ds.normal.x, ds.normal.z);

            // v3.0: Exact point-of-attack deepening breach crater + jagged masonry rim + exposed steel rebar!
            float bwS = std::max(2.2f, ds.breachW);
            float bhS = std::max(1.8f, ds.breachH);
            float hitY = std::max(bhS * 0.52f, ds.pos.y > 0.2f ? ds.pos.y : bhS * 0.55f);
            XMMATRIX scarW = XMMatrixScaling(bwS, bhS, 0.48f)
                * XMMatrixRotationY(yaw)
                * XMMatrixTranslation(ds.pos.x + ds.normal.x * 0.10f, hitY, ds.pos.z + ds.normal.z * 0.10f);
            DrawUnitBox(ctx, objectCB, fallbackWhite, scarW, crackMat, shadowPass);
            if (ds.damage >= 1.4f)
            {
                // Exposed dark bent steel rebar rods inside deep structural breach
                PbrMaterial rebarMat; rebarMat.baseColorFactor = { 0.22f, 0.18f, 0.16f, 1.0f }; rebarMat.metallicFactor = 0.85f; rebarMat.roughnessFactor = 0.45f;
                for (int ri = -1; ri <= 1; ++ri)
                {
                    XMMATRIX rbW = XMMatrixScaling(0.08f, bhS * 0.82f, 0.08f) * XMMatrixRotationZ(ri * 0.18f) * XMMatrixRotationY(yaw)
                        * XMMatrixTranslation(ds.pos.x + ds.normal.x * 0.28f + (-ds.normal.z) * (ri * bwS * 0.22f), hitY, ds.pos.z + ds.normal.z * 0.28f + ds.normal.x * (ri * bwS * 0.22f));
                    DrawUnitBox(ctx, objectCB, fallbackWhite, rbW, rebarMat, shadowPass);
                }
            }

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
                    const bool useWorker = m_citizenModels[3].IsLoaded();
                    GltfModel& workerModel = useWorker ? m_citizenModels[3] : m_playerModel;
                    if (workerModel.IsLoaded())
                    {
                        int wAnim = useWorker ? m_citizenWalk[3] : m_playerWalk;
                        workerModel.UpdateAnimation(wAnim >= 0 ? wAnim : 0, wk.animTime);
                        XMMATRIX ww = XMMatrixScaling(1.04f, 1.00f, 1.02f) * XMMatrixRotationY(wk.yaw) * XMMatrixTranslation(wk.pos.x, wk.pos.y, wk.pos.z);
                        HumanAppearance wa = MakePedAppearance(static_cast<size_t>(wi) + 7, { 1, 1, 1, 1 });
                        wa.jacket = { 0.96f, 0.46f, 0.08f, 1.0f }; // Hi-vis orange vest
                        wa.pants  = { 0.24f, 0.34f, 0.48f, 1.0f }; // Work jeans
                        wa.shoes  = { 0.38f, 0.24f, 0.14f, 1.0f }; // Work boots
                        workerModel.Draw(ctx, objectCB, boneCB, ww, fallbackWhite, shadowPass, transparentPass, { 1, 1, 1, 1 }, useWorker ? nullptr : &wa);
                    }
                }
            }
        }
    }

    // 4a2. Police Officers & Patrol Cruisers with Alternating Flashing Red/Blue Lightbars!
    if (!gp.policeUnits.empty())
    {
        PbrMaterial redLight, blueLight;
        redLight.baseColorFactor  = { 1.0f, 0.12f, 0.10f, 1.0f }; redLight.emissiveBoost  = 4.5f;
        blueLight.baseColorFactor = { 0.12f, 0.42f, 1.0f, 1.0f }; blueLight.emissiveBoost = 4.5f;

        for (const auto& pu : gp.policeUnits)
        {
            bool flashA = (std::sin(pu.sirenPhase) >= 0.0f);
            if (pu.isCruiser)
            {
                if (!VehicleBeyondCullDistance(cc, pu.pos, shadowPass))
                    DrawDetailedVehicle(ctx, objectCB, boneCB, carDamageCB, fallbackWhite, { pu.pos.x, physics::GetSurfaceHeight(pu.pos.x, pu.pos.z, pu.pos.y), pu.pos.z }, pu.yaw, pu.animTime * 4.0f, { 0.10f, 0.12f, 0.16f, 1.0f }, true, pu.sirenPhase, shadowPass, transparentPass, VehicleKind::PoliceInterceptor, pu.moveSpeed, 0.0f, nullptr, pu.doorOpenAngle);
            }
            else
            {
                const bool useOfficer = m_citizenModels[5].IsLoaded();
                GltfModel& officerModel = useOfficer ? m_citizenModels[5] : m_playerModel;
                if (officerModel.IsLoaded())
                {
                    int oAnim = useOfficer ? (m_citizenRun[5] >= 0 ? m_citizenRun[5] : m_citizenWalk[5])
                                           : (m_playerRun >= 0 ? m_playerRun : (m_playerWalk >= 0 ? m_playerWalk : 0));
                    officerModel.UpdateAnimation(oAnim >= 0 ? oAnim : 0, pu.animTime);
                    // v4.3.0: Visible hit-flinch / head-snap / stagger reaction on ALL police officers!
                    if (pu.hitReactTimer > 0.0f || pu.staggerTimer > 0.0f)
                    {
                        float fl = std::sin(std::clamp(std::max(pu.hitReactTimer, pu.staggerTimer * 0.7f) / 0.45f, 0.0f, 1.0f) * 3.14159f);
                        float d = pu.hitReactDir;
                        UpperBodyPose op; op.active = true;
                        op.spineEuler    = { -0.04f * fl, 0.22f * d * fl, -0.08f * d * fl }; // keep hips/legs upright & planted!
                        op.chestEuler    = { -0.24f * fl, 0.36f * d * fl, -0.14f * d * fl }; // crisp ~14 deg upper-chest recoil
                        op.headEuler     = { -0.36f * fl, 0.50f * d * fl,  0.18f * d * fl }; // sharp head snap
                        op.armREuler     = { 0.82f * fl,  0.14f * fl, 0.32f * fl };
                        op.armLEuler     = { 0.82f * fl,  0.14f * fl, 0.32f * fl };
                        op.foreArmREuler = { 1.18f * fl, 0.0f, 0.0f };
                        op.foreArmLEuler = { 1.18f * fl, 0.0f, 0.0f };
                        officerModel.ApplyUpperBodyPose(op);
                    }
                    else if (pu.isAiming)
                    {
                        UpperBodyPose op; op.active = true;
                        op.armREuler = { 1.25f, 0.12f, 0.06f };
                        op.foreArmREuler = { 0.18f, 0.0f, 0.0f };
                        op.armLEuler = { 1.15f, 0.25f, 0.04f };
                        op.foreArmLEuler = { 0.35f, 0.0f, 0.0f };
                        officerModel.ApplyUpperBodyPose(op);
                    }
                    XMMATRIX ow = XMMatrixRotationY(pu.yaw) * XMMatrixTranslation(pu.pos.x, pu.pos.y, pu.pos.z);
                    HumanAppearance oa = MakePedAppearance(static_cast<size_t>(&pu - gp.policeUnits.data()) + 2, { 1, 1, 1, 1 });
                    oa.jacket = { 0.12f, 0.20f, 0.44f, 1.0f }; // Dark navy police uniform
                    oa.pants  = { 0.10f, 0.15f, 0.32f, 1.0f };
                    oa.shoes  = { 0.08f, 0.08f, 0.10f, 1.0f };
                    officerModel.Draw(ctx, objectCB, boneCB, ow, fallbackWhite, shadowPass, transparentPass, { 1, 1, 1, 1 }, useOfficer ? nullptr : &oa);
                }
                // v3.0.0 audit fix: untextured box police cap removed; the sculpted officer head shows cleanly.
            }
        }
    }

    // 4a2a. v3.0: Collapsing Buildings & Multi-Day Construction Crew Rebuild Stages (0-100% day-by-day!)
    if (!transparentPass)
    {
        PbrMaterial steelMat; steelMat.baseColorFactor = { 0.28f, 0.30f, 0.34f, 1.0f }; steelMat.metallicFactor = 0.82f; steelMat.roughnessFactor = 0.42f;
        PbrMaterial coneMat2; coneMat2.baseColorFactor = { 0.98f, 0.42f, 0.05f, 1.0f }; coneMat2.roughnessFactor = 0.55f;
        PbrMaterial scorchMat; scorchMat.baseColorFactor = { 0.14f, 0.12f, 0.11f, 1.0f }; scorchMat.roughnessFactor = 0.96f;
        for (const auto& b : gp.destructibleBuildings)
        {
            // v3.3.0: Visible scorch & structural crack damage patches at <=75% and <=50% integrity!
            if (!b.collapsing && !b.collapsed && b.warningTimer <= 0.0f)
            {
                float hpFrac = b.hp / std::max(b.maxHp, 1.0f);
                if (hpFrac <= 0.75f)
                {
                    float sev = (hpFrac <= 0.50f) ? 1.0f : 0.60f;
                    float bandH = std::min(b.height * 0.28f, 4.5f) * sev;
                    DrawUnitBox(ctx, objectCB, fallbackWhite,
                        XMMatrixScaling(b.width + 0.14f, bandH, b.depth + 0.14f)
                        * XMMatrixTranslation(b.center.x, b.center.y + b.height * 0.22f, b.center.z),
                        scorchMat, shadowPass);
                    if (hpFrac <= 0.50f)
                    {
                        DrawUnitBox(ctx, objectCB, fallbackWhite,
                            XMMatrixScaling(b.width * 0.55f, b.height * 0.52f, b.depth + 0.16f)
                            * XMMatrixTranslation(b.center.x + b.fallDirX * b.width * 0.18f, b.center.y + b.height * 0.36f, b.center.z),
                            scorchMat, shadowPass);
                    }
                }
                continue;
            }
            const auto& bMat = m_materials[static_cast<int>(b.matKind == 1 ? StaticMatBucket::Brick : (b.matKind == 2 ? StaticMatBucket::Glass : StaticMatBucket::Concrete))];
            if (b.warningTimer > 0.0f && !b.collapsing && !b.collapsed)
            {
                // Telegraph: standing building slowly tilts and creaks before the heavy collapse.
                float pivX = b.center.x + b.fallDirX * b.width * 0.5f;
                float pivZ = b.center.z + b.fallDirZ * b.depth * 0.5f;
                XMMATRIX lean = XMMatrixTranslation(b.center.x - pivX, 0.0f, b.center.z - pivZ)
                    * XMMatrixRotationX(b.collapseTiltX) * XMMatrixRotationZ(b.collapseTiltZ)
                    * XMMatrixTranslation(pivX, b.center.y, pivZ);
                XMMATRIX body = XMMatrixScaling(b.width, b.height, b.depth)
                    * XMMatrixTranslation(0.0f, b.height * 0.5f, 0.0f) * lean;
                DrawUnitBox(ctx, objectCB, fallbackWhite, body, bMat, shadowPass);
            }
            else if (b.collapsing)
            {
                // v3.0 staged collapse: lean about the base edge on the damaged side, then the upper mass
                // drops floor-by-floor (accelerating at ~0.70 g) onto a growing compacted rubble stack.
                float cp = std::clamp(b.collapseProgress, 0.0f, 1.0f);
                float drop = std::clamp(b.collapseDrop, 0.0f, b.height);
                int floors = std::max(1, static_cast<int>(std::round(b.height / 3.6f)));
                float floorH = b.height / static_cast<float>(floors);
                int dropped = std::min(floors, static_cast<int>(cp * floors + 0.001f));
                float rubbleH = std::max(0.0f, static_cast<float>(dropped) * floorH * 0.38f);
                // Compacted rubble stack at the base, spreading slightly toward the fall side
                if (dropped > 0)
                {
                    float spread = 1.0f + 0.10f * cp;
                    DrawUnitBox(ctx, objectCB, fallbackWhite,
                        XMMatrixScaling(b.width * spread, std::max(0.3f, rubbleH), b.depth * spread)
                        * XMMatrixTranslation(b.center.x + b.fallDirX * cp * 1.2f, b.center.y + rubbleH * 0.5f, b.center.z + b.fallDirZ * cp * 1.2f),
                        bMat, shadowPass);
                }
                // Remaining standing upper mass: intact floors descending together, drawn as floor slabs
                float topY = b.height - drop;
                float baseY = std::max(rubbleH, 0.0f);
                int remain = std::max(0, floors - dropped);
                // Pivot at base edge on the fall side
                float pivX = b.center.x + b.fallDirX * b.width * 0.5f;
                float pivZ = b.center.z + b.fallDirZ * b.depth * 0.5f;
                XMMATRIX lean = XMMatrixTranslation(b.center.x - pivX, 0.0f, b.center.z - pivZ)
                    * XMMatrixRotationX(b.collapseTiltX) * XMMatrixRotationZ(b.collapseTiltZ)
                    * XMMatrixTranslation(pivX, b.center.y, pivZ);
                for (int fl = 0; fl < remain; ++fl)
                {
                    float y0 = baseY + (topY - baseY) * (static_cast<float>(fl) / std::max(1, remain));
                    float y1 = baseY + (topY - baseY) * (static_cast<float>(fl + 1) / std::max(1, remain));
                    float sh = std::max(0.15f, y1 - y0);
                    float inset = (fl % 2 == 0) ? 1.0f : 0.985f;
                    XMMATRIX slab = XMMatrixScaling(b.width * inset, sh * 0.96f, b.depth * inset)
                        * XMMatrixTranslation(0.0f, y0 + sh * 0.5f, 0.0f) * lean;
                    DrawUnitBox(ctx, objectCB, fallbackWhite, slab, (fl % 3 == 2) ? scorchMat : bMat, shadowPass);
                }
                if (remain == 0)
                {
                    float moundH = std::max(1.0f, b.height * 0.14f);
                    DrawUnitBox(ctx, objectCB, fallbackWhite,
                        XMMatrixScaling(b.width * 1.05f, moundH, b.depth * 1.05f)
                        * XMMatrixTranslation(b.center.x + b.fallDirX * 1.5f, b.center.y + moundH * 0.5f, b.center.z + b.fallDirZ * 1.5f),
                        bMat, shadowPass);
                }
            }
            else if (b.collapsed)
            {
                float prog = std::clamp(b.rebuildDaysDone / std::max(b.rebuildDaysTotal, 0.1f), 0.0f, 1.0f);
                // Stage 1 (0-15%): Concrete/brick rubble mound + orange safety cones/barricades + concrete foundation slab
                if (prog < 0.22f)
                {
                    float rFade = 1.0f - std::clamp((prog - 0.10f) / 0.12f, 0.0f, 1.0f);
                    // v3.0 directional sloped rubble mound: low skirt + stepped tiers rising toward the fall side
                    float moundH = std::clamp(b.height * 0.15f, 1.4f, 5.5f) * rFade + 0.3f;
                    float spreadX = b.width * 0.5f + (b.toppleMode ? b.height * 0.22f : 3.0f);
                    float spreadZ = b.depth * 0.5f + (b.toppleMode ? b.height * 0.22f : 3.0f);
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(spreadX * 2.0f, 0.45f * rFade + 0.2f, spreadZ * 2.0f) * XMMatrixTranslation(b.center.x + b.fallDirX * 1.0f, b.center.y + 0.25f, b.center.z + b.fallDirZ * 1.0f), m_materials[static_cast<int>(StaticMatBucket::Concrete)], shadowPass);
                    for (int tier = 0; tier < 4; ++tier)
                    {
                        float tk = static_cast<float>(tier) / 4.0f;
                        float tw = b.width * (0.86f - 0.17f * tier);
                        float td = b.depth * (0.84f - 0.17f * tier);
                        float th = moundH * (0.25f + 0.0f * tk);
                        float ox = b.fallDirX * (0.6f + 1.1f * tier) + ((tier % 2) ? 0.5f : -0.4f);
                        float oz = b.fallDirZ * (0.6f + 1.1f * tier) + ((tier % 2) ? -0.3f : 0.45f);
                        float yc = 0.35f + th * (static_cast<float>(tier) + 0.5f);
                        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(tw, th, td) * XMMatrixRotationY(0.12f * tier - 0.18f) * XMMatrixTranslation(b.center.x + ox, b.center.y + yc, b.center.z + oz), (tier % 2) ? bMat : m_materials[static_cast<int>(StaticMatBucket::Concrete)], shadowPass);
                    }
                }
                // Fresh poured concrete foundation slab (visible from 8% onward)
                if (prog >= 0.08f)
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(b.width + 0.4f, 0.45f, b.depth + 0.4f) * XMMatrixTranslation(b.center.x, b.center.y + 0.22f, b.center.z), m_materials[static_cast<int>(StaticMatBucket::Concrete)], shadowPass);
                // Perimeter orange safety cones & barricades throughout construction (5%..99%)
                if (prog >= 0.05f && prog < 0.99f)
                {
                    for (int ci = -1; ci <= 1; ++ci)
                    {
                        float cx = b.center.x + ci * (b.width * 0.40f);
                        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.42f, 0.72f, 0.42f) * XMMatrixTranslation(cx, b.center.y + 0.36f, b.center.z + b.depth * 0.5f + 1.4f), coneMat2, shadowPass);
                        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.42f, 0.72f, 0.42f) * XMMatrixTranslation(cx, b.center.y + 0.36f, b.center.z - b.depth * 0.5f - 1.4f), coneMat2, shadowPass);
                    }
                }
                // Stage 2 (15-99%): Steel I-beam column & girder skeleton rising floor-by-floor!
                if (prog >= 0.15f)
                {
                    float steelFrac = std::clamp((prog - 0.15f) / 0.35f, 0.12f, 1.0f);
                    float steelH = b.height * steelFrac;
                    float hx = b.width * 0.46f, hz = b.depth * 0.46f;
                    for (float sx : { -hx, hx })
                        for (float sz : { -hz, hz })
                            DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.42f, steelH, 0.42f) * XMMatrixTranslation(b.center.x + sx, b.center.y + steelH * 0.5f, b.center.z + sz), steelMat, shadowPass);
                    int floors = std::max(1, static_cast<int>(steelH / 4.0f));
                    for (int fl = 1; fl <= floors; ++fl)
                    {
                        float fy = b.center.y + static_cast<float>(fl) * 4.0f;
                        if (fy > b.center.y + steelH + 0.2f) break;
                        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(b.width * 0.94f, 0.26f, 0.30f) * XMMatrixTranslation(b.center.x, fy, b.center.z + hz), steelMat, shadowPass);
                        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(b.width * 0.94f, 0.26f, 0.30f) * XMMatrixTranslation(b.center.x, fy, b.center.z - hz), steelMat, shadowPass);
                        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.30f, 0.26f, b.depth * 0.94f) * XMMatrixTranslation(b.center.x + hx, fy, b.center.z), steelMat, shadowPass);
                        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.30f, 0.26f, b.depth * 0.94f) * XMMatrixTranslation(b.center.x - hx, fy, b.center.z), steelMat, shadowPass);
                    }
                }
                // Stage 3 & 4 (45-99%): Exterior masonry/glass walls & floor slabs climbing upward day-by-day!
                if (prog >= 0.45f)
                {
                    float wallFrac = std::clamp((prog - 0.45f) / 0.52f, 0.08f, 0.98f);
                    float wallH = b.height * wallFrac;
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(b.width * 0.96f, wallH, b.depth * 0.96f) * XMMatrixTranslation(b.center.x, b.center.y + wallH * 0.5f, b.center.z), bMat, shadowPass);
                }
                // Active Hard-Hat Construction Crew working on site (10%..98%)!
                const bool useCrew = m_citizenModels[3].IsLoaded();
                GltfModel& crewModel = useCrew ? m_citizenModels[3] : m_playerModel;
                if (prog >= 0.10f && prog < 0.98f && crewModel.IsLoaded())
                {
                    for (int wi = 0; wi < 2; ++wi)
                    {
                        float wx = b.center.x + (wi == 0 ? -2.2f : 2.2f);
                        float wz = b.center.z + b.depth * 0.5f + 2.2f;
                        float wy = physics::GetTerrainHeight(wx, wz);
                        int cAnim = useCrew ? m_citizenIdle[3] : m_playerIdle;
                        crewModel.UpdateAnimation(cAnim >= 0 ? cAnim : 0, gp.lastTimeOfDay * 3600.0f + wi * 1.7f);
                        XMMATRIX ww = XMMatrixRotationY(wi == 0 ? 3.14159f : 2.8f) * XMMatrixTranslation(wx, wy, wz);
                        HumanAppearance crewApp;
                        crewApp.skin = { 0.86f, 0.68f, 0.54f, 1.0f }; crewApp.hair = { 0.18f, 0.14f, 0.10f, 1.0f };
                        crewApp.jacket = { 0.98f, 0.48f, 0.06f, 1.0f }; // High-vis construction vest!
                        crewApp.pants  = { 0.18f, 0.24f, 0.36f, 1.0f };
                        crewApp.shoes  = { 0.22f, 0.15f, 0.09f, 1.0f };
                        crewModel.Draw(ctx, objectCB, boneCB, ww, fallbackWhite, shadowPass, false, { 1, 1, 1, 1 }, useCrew ? nullptr : &crewApp);
                    }
                }
            }
        }
    }

    // v3.3.0: Red-cube death/blood boxes removed! Subtle dark ground decals render as soft alpha quads in transparent pass.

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

    // 4c. Dynamic Oklahoma 3D Rain Streaks (when weather.rainIntensity > 0.1f!)
    if (!shadowPass && !transparentPass && gp.weather.rainIntensity > 0.10f)
    {
        PbrMaterial rainMat;
        rainMat.baseColorFactor = { 0.78f, 0.86f, 0.96f, 1.0f };
        rainMat.emissiveBoost = 0.25f + gp.weather.lightningFlash * 0.9f;
        int nDrops = static_cast<int>(gp.weather.rainIntensity * 110.0f);
        for (int pi = 0; pi < activePlayers; ++pi)
        {
            const XMFLOAT3& cp = gp.players[pi].pos;
            for (int di = 0; di < nDrops; ++di)
            {
                float s = static_cast<float>(di) * 1.37f + static_cast<float>(pi) * 19.0f;
                float rx = cp.x + std::sin(s * 12.7f) * 26.0f;
                float rz = cp.z + std::cos(s * 9.3f) * 26.0f;
                float ry = 22.0f - std::fmod((gp.lastTimeOfDay * 3600.0f) * 26.0f + s * 7.1f, 22.0f);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.03f, 0.75f, 0.03f) * XMMatrixTranslation(rx, ry, rz), rainMat, false);
            }
        }
    }

    // 4d. OKC Street Dinosaur Race AI Racers!
    if (gp.race.active)
    {
        for (size_t ri = 0; ri < gp.race.aiRacers.size(); ++ri)
        {
            const auto& ar = gp.race.aiRacers[ri];
            GltfModel* mdl = GetSpeciesModel(gp, ar.speciesIdx);
            if (!mdl || !mdl->IsLoaded()) continue;
            const auto& sp = gp.species[std::clamp(ar.speciesIdx, 0, static_cast<int>(gp.species.size()) - 1)];
            int anim = mdl->FindAnimation(gp.race.countdown > 0.0f ? "idle" : "run");
            if (anim < 0) anim = mdl->FindAnimation("walk");
            mdl->UpdateAnimation(anim, gp.race.countdown > 0.0f ? 0.0f : ar.animTime);
            mdl->ApplyDinoAmbientPose((gp.lastTimeOfDay * 3600.0f), static_cast<float>(ri) * 1.4f, !gp.IsSpeciesCarnivore(ar.speciesIdx), sp.canFly, gp.race.countdown <= 0.0f, ar.speed);
            float sc = sp.targetHeight / std::max(mdl->GetHeight(), 0.1f);
            float ry = physics::GetTerrainHeight(ar.pos.x, ar.pos.z);
            XMMATRIX rw = XMMatrixScaling(sc, sc, sc) * XMMatrixRotationY(ar.yaw) * XMMatrixTranslation(ar.pos.x, ry, ar.pos.z);
            mdl->Draw(ctx, objectCB, boneCB, rw, fallbackWhite, shadowPass, transparentPass, { sp.tint.x, sp.tint.y, sp.tint.z, 1.0f }, nullptr, 3);
        }
    }

    // 5. Wild Dinosaurs (predators switch to Run animation when chasing!)
    // v3.3.0: Skip during transparent pass & cull outside viewport view cone for 60 FPS split-screen!
    if (!transparentPass)
    for (const auto& wd : gp.wildDinos)
    {
        if (wd.tamed) continue;
        const auto& sp = gp.species[std::clamp(wd.speciesIdx, 0, static_cast<int>(gp.species.size()) - 1)];
        float dinoBoundR = std::clamp(sp.targetHeight * 1.15f, 3.0f, 14.0f);
        float wdMaxD = shadowPass ? (cc.isFarShadow ? 120.0f : 65.0f) : (splitN >= 3 ? 130.0f : 185.0f);
        if (!IsInViewCone(cc, wd.pos, wdMaxD, 16.0f, dinoBoundR)) continue;
        GltfModel* mdl = GetSpeciesModel(gp, wd.speciesIdx);
        if (!mdl || !mdl->IsLoaded()) continue;
        int anim = (wd.moveSpeed > 0.25f) ? mdl->FindAnimation(wd.aggro ? "run" : "walk") : mdl->FindAnimation("idle");
        float evalT = (wd.moveSpeed > 0.25f) ? wd.animTime : (anim >= 0 ? wd.animTime : 0.0f);
        if (anim < 0) anim = mdl->FindAnimation("walk");
        mdl->UpdateAnimation(anim, evalT);
        mdl->ApplyDinoAmbientPose((gp.lastTimeOfDay * 3600.0f), static_cast<float>(&wd - gp.wildDinos.data()) * 1.37f, !gp.IsSpeciesCarnivore(wd.speciesIdx), sp.canFly, wd.moveSpeed > 0.25f, wd.moveSpeed);
        float nativeH = std::max(mdl->GetHeight(), 0.1f);
        float sc = sp.targetHeight / nativeH;
        XMFLOAT4 tint = { sp.tint.x, sp.tint.y, sp.tint.z, 1.0f };
        if (wd.aggro) { tint.x *= 1.15f; tint.y *= 0.88f; tint.z *= 0.85f; }
        float wgy = physics::GetTerrainHeight(wd.pos.x, wd.pos.z);
        float wy = sp.canFly ? std::max(wd.pos.y, wgy) : wgy;
        XMMATRIX w = XMMatrixScaling(sc, sc, sc) * XMMatrixRotationY(wd.yaw) * XMMatrixTranslation(wd.pos.x, wy, wd.pos.z);
        mdl->Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, tint, nullptr, 3);
    }

    // 6. Active Players + Owned Dinosaurs + Active Arena NPC Opponent
    XMFLOAT4 playerTints[4] = {
        { 1.0f, 1.0f, 1.0f, 1.0f },
        { 0.78f, 0.92f, 1.15f, 1.0f },
        { 0.82f, 1.12f, 0.82f, 1.0f },
        { 1.15f, 0.86f, 0.78f, 1.0f }
    };
    if (!transparentPass)
    for (int pi = 0; pi < activePlayers; ++pi)
    {
        const auto& p = gp.players[pi];
        if (m_playerModel.IsLoaded() && p.drivingVehicleIdx < 0)
        {
            bool ridingOwned = (p.ridingDinoIdx >= 0 && p.ridingDinoIdx < static_cast<int>(p.dinos.size()));
            bool ridingWild  = (p.tamingWildIdx >= 0 && p.tamingWildIdx < static_cast<int>(gp.wildDinos.size())
                                && !gp.wildDinos[p.tamingWildIdx].tamed && gp.wildDinos[p.tamingWildIdx].respawnTimer <= 0.0f);
            bool mounted = ridingOwned || ridingWild;
            const bool playerRunning = p.isMoving && (p.isSprinting || p.moveSpeed > 6.2f);
            int anim = mounted ? (m_playerRide >= 0 ? m_playerRide : (m_playerIdle >= 0 ? m_playerIdle : 0))
                               : (p.isMoving ? ((playerRunning && m_playerRun >= 0) ? m_playerRun : (m_playerWalk >= 0 ? m_playerWalk : 0))
                                             : (m_playerIdle >= 0 ? m_playerIdle : 0));
            m_playerModel.UpdateAnimation(anim, p.animTime);

            UpperBodyPose ubp;
            int magIdx = GameplayState::GetWeaponMagIndex(p.equippedTool);
            if (p.reloadTimer > 0.0f)
            {
                ubp.active = true;
                float cyc = std::sin(p.reloadTimer * 8.0f) * 0.22f;
                ubp.armREuler = { 0.95f + cyc, -0.35f, 0.0f }; ubp.foreArmREuler = { 0.85f, 0.0f, 0.0f };
                ubp.armLEuler = { 1.05f - cyc,  0.42f, 0.0f }; ubp.foreArmLEuler = { 0.75f, 0.0f, 0.0f };
            }
            else if (p.swingAnimTimer > 0.0f && p.swingAnimDuration > 0.01f)
            {
                ubp.active = true;
                float t = 1.0f - std::clamp(p.swingAnimTimer / p.swingAnimDuration, 0.0f, 1.0f);
                if (p.swingAnimKind == 1 || p.swingAnimKind == 2)
                {
                    // v4.3.0: Anatomically natural 3-phase axe/pickaxe chop (clean overhead-front windup -> forward chop -> balanced recovery; zero elbow hyperextension or torso clipping!)
                    float wind   = std::clamp(t / 0.32f, 0.0f, 1.0f);
                    float strike = std::clamp((t - 0.32f) / 0.36f, 0.0f, 1.0f);
                    float recov  = std::clamp((t - 0.68f) / 0.32f, 0.0f, 1.0f);
                    float sWind  = wind * wind * (3.0f - 2.0f * wind);
                    float sStrk  = strike * strike * (3.0f - 2.0f * strike);
                    float sRecv  = recov * recov * (3.0f - 2.0f * recov);
                    float spinePitch = -0.14f * sWind + 0.32f * sStrk - 0.18f * sRecv;
                    float spineYaw   = -0.26f * sWind + 0.56f * sStrk - 0.30f * sRecv;
                    // Canonical forward arm raise strictly in [0.25 .. 1.65 rad], arms held cleanly in front of chest
                    float armFwdR    = 0.35f + 1.25f * sWind - 1.30f * sStrk + 0.18f * sRecv;
                    float armFwdL    = 0.32f + 1.15f * sWind - 1.18f * sStrk + 0.16f * sRecv;
                    float elbowFlex  = std::clamp(0.45f + 0.65f * sWind - 0.42f * sStrk + 0.22f * sRecv, 0.22f, 1.25f);
                    float wristSnap  = -0.22f * sWind + 0.48f * sStrk - 0.26f * sRecv;
                    ubp.spineEuler    = { spinePitch * 0.45f, spineYaw * 0.45f, 0.0f };
                    ubp.chestEuler    = { spinePitch * 0.55f, spineYaw * 0.55f, 0.0f };
                    ubp.headEuler     = { -spinePitch * 0.30f, -spineYaw * 0.35f, 0.0f };
                    ubp.armREuler     = { armFwdR, 0.18f * sWind + 0.26f * sStrk, 0.24f * sWind + 0.12f * (1.0f - sStrk) };
                    ubp.foreArmREuler = { elbowFlex, 0.0f, 0.0f };
                    ubp.handREuler    = { wristSnap, 0.0f, 0.0f };
                    ubp.armLEuler     = { armFwdL, 0.28f * sWind + 0.22f * sStrk, 0.18f * sWind + 0.10f * (1.0f - sStrk) };
                    ubp.foreArmLEuler = { std::clamp(elbowFlex + 0.12f, 0.25f, 1.35f), 0.0f, 0.0f };
                }
                else if (p.swingAnimKind == 3)
                {
                    // Full-body diagonal sword slash with hip/spine twist & smooth recovery
                    float sT = t * t * (3.0f - 2.0f * t);
                    ubp.spineEuler    = { 0.08f + 0.14f * std::sin(sT * 3.14159f), -0.36f + sT * 0.78f, 0.0f };
                    ubp.chestEuler    = { 0.12f, -0.52f + sT * 1.12f, 0.06f };
                    ubp.armREuler     = { 2.25f - sT * 2.15f, -0.65f + sT * 1.35f, 0.35f - sT * 0.45f };
                    ubp.foreArmREuler = { 0.45f - 0.25f * std::sin(sT * 3.14159f), 0.0f, 0.0f };
                    ubp.armLEuler     = { 0.48f, 0.32f, -0.18f };
                }
                else if (p.swingAnimKind == 4)
                {
                    // v3.3.0: Weight-shifted full-body left jab (coil -> hip/torso twist + lead shoulder drive -> recovery)
                    float coil   = std::clamp(t / 0.22f, 0.0f, 1.0f);
                    float snap   = std::sin(std::clamp((t - 0.15f) / 0.60f, 0.0f, 1.0f) * 3.14159f);
                    float sCoil  = coil * coil * (3.0f - 2.0f * coil);
                    ubp.spineEuler    = { 0.12f * snap, 0.16f * sCoil - 0.42f * snap, -0.06f * snap };
                    ubp.chestEuler    = { 0.16f * snap, 0.22f * sCoil - 0.62f * snap, -0.08f * snap };
                    ubp.headEuler     = { -0.08f * snap, 0.32f * snap, 0.0f };
                    ubp.armLEuler     = { 0.68f + snap * 1.05f + p.meleeContactAlign * 0.18f, 0.18f - 0.12f * snap, -0.12f * snap }; // v4.4.0 strike-target IK contact alignment toward the opponent
                    ubp.foreArmLEuler = { std::max(0.08f, 1.05f * (1.0f - snap * 0.92f)), 0.0f, 0.0f };
                    ubp.armREuler     = { 0.92f - 0.18f * snap, -0.28f, 0.10f };
                    ubp.foreArmREuler = { 1.28f, 0.0f, 0.0f };
                }
                else if (p.swingAnimKind == 5)
                {
                    // v3.3.0: Weight-shifted full-body right cross/hook (rear hip load -> explosive torso whip -> follow-through)
                    float coil   = std::clamp(t / 0.26f, 0.0f, 1.0f);
                    float snap   = std::sin(std::clamp((t - 0.18f) / 0.64f, 0.0f, 1.0f) * 3.14159f);
                    float sCoil  = coil * coil * (3.0f - 2.0f * coil);
                    ubp.spineEuler    = { 0.18f * snap, -0.28f * sCoil + 0.56f * snap, 0.10f * snap };
                    ubp.chestEuler    = { 0.20f * snap, -0.36f * sCoil + 0.78f * snap, 0.12f * snap };
                    ubp.headEuler     = { -0.10f * snap, -0.38f * snap, 0.0f };
                    ubp.armREuler     = { 0.72f + snap * 1.12f + p.meleeContactAlign * 0.18f, -0.22f + 0.34f * snap, 0.18f * snap }; // v4.4.0 strike-target IK contact alignment toward the opponent
                    ubp.foreArmREuler = { std::max(0.10f, 1.10f * (1.0f - snap * 0.88f)), 0.0f, 0.0f };
                    ubp.armLEuler     = { 0.92f - 0.24f * snap, 0.32f, -0.12f };
                    ubp.foreArmLEuler = { 1.32f, 0.0f, 0.0f };
                }
                else
                {
                    // v3.3.0: Full-body rising uppercut / haymaker with dip & shoulder follow-through
                    float ext = std::sin(t * 3.14159f);
                    ubp.spineEuler    = { -0.14f + ext * 0.28f, -0.25f + ext * 0.68f, 0.10f * ext };
                    ubp.chestEuler    = { -0.18f + ext * 0.42f, -0.30f + ext * 0.88f, 0.12f * ext };
                    ubp.headEuler     = { -0.10f * ext, -0.32f * ext, 0.0f };
                    ubp.armREuler     = { 0.35f + ext * 1.85f, -0.25f + 0.35f * ext, 0.28f };
                    ubp.foreArmREuler = { 1.15f * (1.0f - ext * 0.45f), 0.0f, 0.0f };
                    ubp.armLEuler     = { 0.95f, 0.32f, -0.10f };
                    ubp.foreArmLEuler = { 1.25f, 0.0f, 0.0f };
                }
            }
            else if (p.doorPushTimer > 0.0f)
            {
                ubp.active = true;
                float pushK = std::sin(std::clamp(p.doorPushTimer / 0.45f, 0.0f, 1.0f) * 3.14159f);
                ubp.armREuler     = { 1.45f * pushK, -0.18f * pushK, 0.0f };
                ubp.foreArmREuler = { 0.35f * pushK, 0.0f, 0.0f };
            }
            else if (p.climbing)
            {
                ubp.active = true;
                float cyc = std::sin(p.animTime * 4.5f);
                ubp.armREuler = { 2.2f + cyc * 0.55f, -0.15f, 0.0f }; ubp.foreArmREuler = { 0.65f, 0.0f, 0.0f };
                ubp.armLEuler = { 2.2f - cyc * 0.55f,  0.15f, 0.0f }; ubp.foreArmLEuler = { 0.65f, 0.0f, 0.0f };
            }
            else if (p.swimming)
            {
                ubp.active = true;
                float cyc = std::sin(p.swimPhase * 1.4f);
                ubp.spineEuler = { 0.85f, 0.0f, 0.0f };
                ubp.armREuler = { 1.5f + cyc * 1.1f, -0.2f, 0.35f }; ubp.foreArmREuler = { 0.4f, 0.0f, 0.0f };
                ubp.armLEuler = { 1.5f - cyc * 1.1f,  0.2f, -0.35f }; ubp.foreArmLEuler = { 0.4f, 0.0f, 0.0f };
            }
            else if (magIdx >= 0 && !(playerRunning && !p.isAiming))
            {
                ubp.active = true;
                float swayT = gp.lastTimeOfDay * 3600.0f + static_cast<float>(pi) * 1.7f;
                float idleSwayX = std::sin(swayT * 1.85f) * (p.isAiming ? 0.012f : 0.022f);
                float idleSwayY = std::cos(swayT * 1.25f) * (p.isAiming ? 0.010f : 0.018f);
                float kick = p.weaponRecoil * (p.isAiming ? 0.34f : 0.52f); // v4.4.0 CoD-style recoil kick, tighter while ADS, recovers as weaponRecoil decays
                // v4.1.0: Natural tactical rifle/pistol stance (clamped additive deltas — NEVER lifts arms into T-pose!)
                float aimLift = std::clamp((p.isAiming ? (0.48f - p.camPitch * 0.28f) : 0.24f) + idleSwayX, -0.15f, 0.62f);
                ubp.spineEuler = { p.forwardLean * 0.55f, 0.0f, 0.0f };
                ubp.chestEuler = { p.isAiming ? 0.08f : p.forwardLean * 0.35f, (p.isAiming ? 0.20f : 0.06f) + idleSwayY * 0.5f, 0.0f };
                ubp.headEuler  = { p.isAiming ? std::clamp(-p.camPitch * 0.35f, -0.35f, 0.35f) : 0.0f, p.isAiming ? -0.16f : 0.0f, 0.0f };
                ubp.armREuler     = { aimLift + kick * 0.35f, -0.22f + idleSwayY, 0.10f };
                ubp.foreArmREuler = { 0.48f + kick * 0.25f, 0.0f, 0.0f };
                bool twoHanded = p.isAiming || (p.equippedTool != ToolSlot::Pistol);
                ubp.armLEuler     = { twoHanded ? (aimLift * 0.85f + kick * 0.22f) : 0.18f, twoHanded ? 0.34f : 0.16f, -0.08f };
                const bool pistolAim = p.isAiming && p.equippedTool == ToolSlot::Pistol;
                ubp.foreArmLEuler = { pistolAim ? 0.62f : (twoHanded ? 0.54f : 0.32f), 0.0f, 0.0f };
            }
            else if (p.parachuteOpen && !p.grounded)
            {
                // v4.5.0: Hands raised gripping parachute steering toggles while gliding!
                ubp.active = true;
                ubp.armREuler     = { 1.45f, -0.22f, 0.35f }; ubp.foreArmREuler = { 0.85f, 0.0f, 0.0f };
                ubp.armLEuler     = { 1.45f,  0.22f, -0.35f }; ubp.foreArmLEuler = { 0.85f, 0.0f, 0.0f };
            }
            else if (p.isMoving && p.drivingVehicleIdx < 0 && !ridingOwned)
            {
                // v4.5.0: Natural opposite-phase arm swing + torso counterbalance (never stiff arms locked at sides!)
                ubp.active = true;
                float cyc = std::sin(p.animTime * 6.28318f);
                float strideSway = cyc * (playerRunning ? 0.075f : 0.048f);
                float armSwing   = cyc * (playerRunning ? 0.54f  : 0.32f);
                ubp.spineEuler = { p.forwardLean, strideSway, -p.turnLean * 0.35f };
                ubp.chestEuler = { p.forwardLean * 0.5f, -strideSway * 0.8f, 0.0f };
                ubp.armREuler     = {  armSwing + 0.08f, -0.06f,  0.05f };
                ubp.armLEuler     = { -armSwing + 0.08f,  0.06f, -0.05f };
                ubp.foreArmREuler = { 0.24f + std::max(0.0f,  armSwing) * 0.52f, 0.0f, 0.0f };
                ubp.foreArmLEuler = { 0.24f + std::max(0.0f, -armSwing) * 0.52f, 0.0f, 0.0f };
            }
            else if (!playerRunning && (p.equippedTool == ToolSlot::Axe || p.equippedTool == ToolSlot::Pickaxe || p.equippedTool == ToolSlot::Sword))
            {
                ubp.active = true;
                // Natural relaxed carry angled downward at the hip/side (NEVER straight vertical!)
                ubp.armREuler = { 0.22f, -0.14f, -0.12f }; ubp.foreArmREuler = { 0.36f, 0.0f, 0.0f };
                if (p.equippedTool != ToolSlot::Sword) { ubp.armLEuler = { 0.14f, 0.18f, 0.10f }; ubp.foreArmLEuler = { 0.26f, 0.0f, 0.0f }; }
            }
            else if (p.careActionTimer > 0.0f)
            {
                ubp.active = true;
                ubp.armREuler = { 1.15f + std::sin(p.careActionTimer * 12.0f) * 0.25f, 0.0f, 0.0f };
            }
            if (ubp.active) m_playerModel.ApplyUpperBodyPose(ubp);
            // v3.2.0: close the fingers around a firearm grip (right hand always, left hand when supporting).
            if (magIdx >= 0 && p.respawnTimer <= 0.0f)
            {
                m_playerModel.ApplyFingerGripCurl(true, 1.0f);
                if (p.isAiming && p.equippedTool == ToolSlot::Pistol) m_playerModel.ApplyFingerGripCurl(false, 1.0f);
                else if (p.isAiming || p.equippedTool != ToolSlot::Pistol) m_playerModel.ApplyFingerGripCurl(false, 0.85f);
            }

            XMFLOAT3 saddlePos = p.pos, riderPos = p.pos;
            XMMATRIX bank = XMMatrixIdentity();
            float riderBankRoll = 0.0f, riderBankPitch = 0.0f;
            if (ridingOwned)
            {
                const auto& rdSeat = p.dinos[p.ridingDinoIdx];
                const auto& rdSp = gp.species[std::clamp(rdSeat.speciesIdx, 0, static_cast<int>(gp.species.size()) - 1)];
                float lift = 0.0f;
                if (rdSp.canFly && !p.isFlying)
                    lift = 0.42f; // perched ground pose, body raised so folded wings clear the pavement
                // v4.5.0: Couple rider directly to live dino stride / wingbeat motion so rider moves with the back bone!
                float liveBobY = 0.0f;
                float livePitchBob = 0.0f;
                if (rdSp.canFly && p.isFlying)
                {
                    float flapSig = std::sin(p.flapPhase + rdSeat.animTime * 4.2f);
                    liveBobY = flapSig * 0.14f;
                    livePitchBob = -flapSig * 0.06f;
                }
                else if (p.isMoving)
                {
                    float strideSig = std::sin(rdSeat.animTime * 6.28318f * 2.0f);
                    liveBobY = strideSig * std::clamp(rdSp.targetHeight * 0.032f, 0.05f, 0.18f);
                    livePitchBob = std::cos(rdSeat.animTime * 6.28318f) * 0.045f;
                }
                else
                {
                    liveBobY = std::sin((gp.lastTimeOfDay * 3600.0f) * 2.1f) * 0.035f;
                }
                riderBankRoll = p.flightRoll;
                riderBankPitch = p.flightPitch + livePitchBob;
                bank = XMMatrixRotationZ(riderBankRoll) * XMMatrixRotationX(riderBankPitch);
                saddlePos = gp.GetDinoSaddleWorldPos(rdSeat, riderBankRoll, riderBankPitch, lift + liveBobY);
                float dinoH = gp.GetDinoEffectiveHeight(rdSeat);
                // Match the saddle mesh scale exactly (per-species saddleScale, clamp 0.24..1.90).
                float sScale = std::clamp(dinoH * 0.26f * rdSp.saddleScale, 0.24f, 1.90f);
                float seatTop = saddlePos.y + 0.16f * sScale;
                const float rideHipHeight = 0.80f;
                // Drop the rider origin along the banked up-axis so hips (~0.80 m) sit on the seat.
                // Banked up axis from roll about Z and pitch about X.
                XMFLOAT3 upv = {
                    -std::sin(riderBankRoll),
                    std::cos(riderBankRoll) * std::cos(riderBankPitch),
                    std::cos(riderBankRoll) * std::sin(riderBankPitch)
                };
                riderPos = {
                    saddlePos.x - upv.x * (rideHipHeight - 0.16f * sScale),
                    seatTop - upv.y * rideHipHeight,
                    saddlePos.z - upv.z * (rideHipHeight - 0.16f * sScale)
                };
            }
            else if (ridingWild)
            {
                const auto& wd = gp.wildDinos[p.tamingWildIdx];
                saddlePos = p.pos;
                riderPos = { p.pos.x, p.pos.y - 0.50f, p.pos.z };
                bank = XMMatrixRotationZ(wd.buckRoll) * XMMatrixRotationX(wd.buckPitch);
            }
            // v3.3.0: Real eased full-body collapse/knockdown onto pavement until respawn (zero red-cube pile!)
            float collapseFrac = 0.0f;
            if (p.respawnTimer > 0.0f)
            {
                float elapsedDown = std::clamp(2.5f - p.respawnTimer, 0.0f, 0.48f) / 0.48f;
                collapseFrac = elapsedDown * elapsedDown * (3.0f - 2.0f * elapsedDown);
                ubp.active = true;
                ubp.spineEuler    = { 0.22f * collapseFrac, 0.14f * collapseFrac, 0.08f * collapseFrac };
                ubp.chestEuler    = { 0.18f * collapseFrac, -0.10f * collapseFrac, 0.0f };
                ubp.headEuler     = { 0.32f * collapseFrac, 0.24f * collapseFrac, 0.18f * collapseFrac };
                ubp.armREuler     = { 0.35f * collapseFrac, -0.45f * collapseFrac, 0.55f * collapseFrac };
                ubp.foreArmREuler = { 0.42f * collapseFrac, 0.0f, 0.0f };
                ubp.armLEuler     = { 0.28f * collapseFrac,  0.52f * collapseFrac, -0.48f * collapseFrac };
                ubp.foreArmLEuler = { 0.38f * collapseFrac, 0.0f, 0.0f };
                m_playerModel.ApplyUpperBodyPose(ubp);
            }
            XMMATRIX downed = (p.respawnTimer > 0.0f)
                ? (XMMatrixRotationX(1.52f * collapseFrac) * XMMatrixTranslation(0.0f, 0.11f * collapseFrac, 0.0f))
                : XMMatrixIdentity();
            // v4.1.0: soldier.glb faces +Z; XMMatrixRotationY(yaw) maps +Z to (sin(yaw), 0, cos(yaw)) matching travel direction!
            float humanYaw = p.yaw;
            XMMATRIX w = downed * bank * XMMatrixRotationY(humanYaw) * XMMatrixTranslation(riderPos.x, riderPos.y, riderPos.z);
            HumanAppearance playerApp = MakePlayerAppearance(p);
            if (!(p.cameraMode == 3 && !shadowPass))
                m_playerModel.Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, { 1, 1, 1, 1 }, &playerApp);

            if (!transparentPass && p.equippedTool != ToolSlot::HandsRoar && p.respawnTimer <= 0.0f)
            {
                bool swingingNow = (p.swingAnimTimer > 0.0f);
                XMMATRIX handW;
                if (magIdx >= 0)
                {
                    // v3.2.0 photoreal firearms: barrel (+Z of each gun GLB) points along the aim ray
                    // (player facing, pitched with the camera while aiming), gun up = world up.
                    const float aimPitch = p.isAiming ? std::clamp(p.camPitch, -1.1f, 1.1f) : 0.0f;
                    XMFLOAT3 fwdF = { std::sin(p.yaw) * std::cos(aimPitch), -std::sin(aimPitch), std::cos(p.yaw) * std::cos(aimPitch) };
                    if (p.isAiming && p.aimTargetValid)
                    {
                        float ax = p.aimWorldTarget.x - (riderPos.x + std::sin(p.yaw) * 0.45f);
                        float ay = p.aimWorldTarget.y - (riderPos.y + 1.38f);
                        float az = p.aimWorldTarget.z - (riderPos.z + std::cos(p.yaw) * 0.45f);
                        float al = std::sqrt(ax * ax + ay * ay + az * az);
                        if (al > 0.5f) fwdF = { ax / al, ay / al, az / al };
                    }
                    XMVECTOR fwd = XMVector3Normalize(XMLoadFloat3(&fwdF));
                    XMFLOAT3 upF = { 0.0f, 1.0f, 0.0f };
                    XMVECTOR worldUp = XMLoadFloat3(&upF);
                    XMVECTOR right = XMVector3Normalize(XMVector3Cross(worldUp, fwd));
                    XMVECTOR up = XMVector3Normalize(XMVector3Cross(fwd, right));
                    XMFLOAT3 fF, rF, uF;
                    XMStoreFloat3(&fF, fwd);
                    XMStoreFloat3(&rF, right);
                    XMStoreFloat3(&uF, up);
                    XMFLOAT4X4 gm = {};
                    gm.m[0][0] = rF.x; gm.m[0][1] = rF.y; gm.m[0][2] = rF.z;
                    gm.m[1][0] = uF.x; gm.m[1][1] = uF.y; gm.m[1][2] = uF.z;
                    gm.m[2][0] = fF.x; gm.m[2][1] = fF.y; gm.m[2][2] = fF.z;
                    gm.m[3][3] = 1.0f;

                    // Palm center = between the RightHand (wrist) joint and the middle knuckle, pushed
                    // slightly toward the palm side so the grip sits INSIDE the closed fist.
                    XMMATRIX wristM, knuckM;
                    XMFLOAT4X4 wf = {}, kf = {};
                    if (m_playerModel.GetExactJointWorldMatrix("RightHand", w, wristM)) XMStoreFloat4x4(&wf, wristM);
                    else XMStoreFloat4x4(&wf, m_playerModel.GetRightHandWorldMatrix(w));
                    if (m_playerModel.GetExactJointWorldMatrix("RightHandMiddle1", w, knuckM)) XMStoreFloat4x4(&kf, knuckM);
                    else kf = wf;
                    XMFLOAT3 palm = {
                        wf.m[3][0] + (kf.m[3][0] - wf.m[3][0]) * 0.55f,
                        wf.m[3][1] + (kf.m[3][1] - wf.m[3][1]) * 0.55f,
                        wf.m[3][2] + (kf.m[3][2] - wf.m[3][2]) * 0.55f
                    };
                    // Palm side of the right hand is local +Z (fingers curl toward +Z).
                    {
                        float px = wf.m[2][0], py = wf.m[2][1], pz = wf.m[2][2];
                        float pl = std::sqrt(px * px + py * py + pz * pz);
                        if (pl > 1e-5f) { palm.x += px / pl * 0.018f; palm.y += py / pl * 0.018f; palm.z += pz / pl * 0.018f; }
                    }

                    // Grip center of each gun in its own GLB space (measured from the mesh).
                    XMFLOAT3 gripC = { 0.0f, 0.048f, -0.064f }; // pistol
                    switch (p.equippedTool)
                    {
                    case ToolSlot::Shotgun:         gripC = { 0.0f, 0.085f, -0.150f }; break;
                    case ToolSlot::AssaultRifle:    gripC = { 0.0f, 0.150f, -0.045f }; break;
                    case ToolSlot::SniperRifle:     gripC = { 0.0f, 0.045f, -0.180f }; break;
                    case ToolSlot::RocketLauncher:  gripC = { 0.0f, 0.060f, -0.135f }; break;
                    default: break;
                    }
                    // Row-vector transform of the grip point by the gun orientation.
                    XMFLOAT3 gripW = {
                        gripC.x * gm.m[0][0] + gripC.y * gm.m[1][0] + gripC.z * gm.m[2][0],
                        gripC.x * gm.m[0][1] + gripC.y * gm.m[1][1] + gripC.z * gm.m[2][1],
                        gripC.x * gm.m[0][2] + gripC.y * gm.m[1][2] + gripC.z * gm.m[2][2]
                    };
                    gm.m[3][0] = palm.x - gripW.x;
                    gm.m[3][1] = palm.y - gripW.y;
                    gm.m[3][2] = palm.z - gripW.z;
                    handW = XMLoadFloat4x4(&gm);
                }
                else
                {
                    XMMATRIX gripOrient = swingingNow
                        ? (XMMatrixRotationX(1.35f) * XMMatrixRotationY(3.14159f))
                        : (XMMatrixRotationX(0.55f) * XMMatrixRotationZ(-0.28f) * XMMatrixRotationY(3.14159f));
                    handW = gripOrient * m_playerModel.GetRightHandWorldMatrix(w);
                    handW = XMMatrixTranslation(0.0f, 0.02f, 0.03f) * handW;
                }
                DrawHeldWeapon(ctx, objectCB, boneCB, fallbackWhite, handW, p.equippedTool, shadowPass);
                // v4.5.0: Aligned Call-of-Duty red laser sight converging directly onto screen-center crosshair world target!
                if (!shadowPass && p.isAiming && magIdx >= 0 && p.aimTargetValid)
                {
                    XMFLOAT4X4 hm; XMStoreFloat4x4(&hm, handW);
                    XMFLOAT3 mStart = { hm.m[3][0] + hm.m[2][0] * 0.42f, hm.m[3][1] + hm.m[2][1] * 0.42f + 0.05f, hm.m[3][2] + hm.m[2][2] * 0.42f };
                    float lx = p.aimWorldTarget.x - mStart.x;
                    float ly = p.aimWorldTarget.y - mStart.y;
                    float lz = p.aimWorldTarget.z - mStart.z;
                    float lLen = std::clamp(std::sqrt(lx * lx + ly * ly + lz * lz), 0.4f, 65.0f);
                    XMFLOAT3 lMid = { mStart.x + lx * 0.5f, mStart.y + ly * 0.5f, mStart.z + lz * 0.5f };
                    float lYaw = std::atan2(lx, lz);
                    float lHoriz = std::max(0.001f, std::sqrt(lx * lx + lz * lz));
                    float lPitch = -std::atan2(ly, lHoriz);
                    PbrMaterial laserMat;
                    laserMat.baseColorFactor = { 1.0f, 0.08f, 0.08f, 0.92f };
                    laserMat.emissiveBoost   = 3.2f;
                    laserMat.roughnessFactor = 0.2f;
                    XMMATRIX laserW = XMMatrixScaling(0.014f, 0.014f, lLen)
                        * XMMatrixRotationX(lPitch) * XMMatrixRotationY(lYaw)
                        * XMMatrixTranslation(lMid.x, lMid.y, lMid.z);
                    DrawUnitBox(ctx, objectCB, fallbackWhite, laserW, laserMat, false);
                }
            }

            // v4.5.0: Full skydiving harness (chest/shoulder/hip/leg straps) + slim upper-back pack + parallel vertical risers + toggles + curved 5-cell ram-air canopy
            if (!transparentPass && p.hasParachute && p.ridingDinoIdx < 0 && p.drivingVehicleIdx < 0 && p.respawnTimer <= 0.0f)
            {
                XMMATRIX pBase = XMMatrixRotationY(humanYaw) * XMMatrixTranslation(riderPos.x, riderPos.y, riderPos.z);
                PbrMaterial packMat;    packMat.baseColorFactor    = { 0.10f, 0.11f, 0.14f, 1.0f }; packMat.roughnessFactor    = 0.78f;
                PbrMaterial strapMat;   strapMat.baseColorFactor   = { 0.07f, 0.08f, 0.10f, 1.0f }; strapMat.roughnessFactor   = 0.82f;
                PbrMaterial buckleMat;  buckleMat.baseColorFactor  = { 0.76f, 0.79f, 0.84f, 1.0f }; buckleMat.metallicFactor   = 0.85f; buckleMat.roughnessFactor = 0.28f;
                // Compact dark tactical parachute container snug on upper back
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.26f, 0.36f, 0.11f) * XMMatrixTranslation(0.0f, 1.28f, -0.14f) * pBase, packMat, shadowPass);
                // Snug skydiving harness straps: 2 vertical front shoulder straps + shoulder wrap + horizontal chest buckle + hip belt + 2 thigh loops
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.055f, 0.50f, 0.032f) * XMMatrixTranslation(-0.16f, 1.23f,  0.135f) * pBase, strapMat, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.055f, 0.50f, 0.032f) * XMMatrixTranslation( 0.16f, 1.23f,  0.135f) * pBase, strapMat, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.060f, 0.032f, 0.27f) * XMMatrixTranslation(-0.17f, 1.48f,  0.00f)  * pBase, strapMat, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.060f, 0.032f, 0.27f) * XMMatrixTranslation( 0.17f, 1.48f,  0.00f)  * pBase, strapMat, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.36f,  0.045f, 0.036f) * XMMatrixTranslation( 0.00f, 1.32f,  0.145f) * pBase, strapMat, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.07f,  0.058f, 0.044f) * XMMatrixTranslation( 0.00f, 1.32f,  0.152f) * pBase, buckleMat, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.38f,  0.050f, 0.27f)  * XMMatrixTranslation( 0.00f, 0.98f,  0.00f)  * pBase, strapMat, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.16f,  0.055f, 0.22f)  * XMMatrixTranslation(-0.12f, 0.84f,  0.01f)  * pBase, strapMat, shadowPass);
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.16f,  0.055f, 0.22f)  * XMMatrixTranslation( 0.12f, 0.84f,  0.01f)  * pBase, strapMat, shadowPass);
                if (p.parachuteOpen)
                {
                    PbrMaterial canopyMain; canopyMain.baseColorFactor = { 0.14f, 0.54f, 0.92f, 1.0f }; canopyMain.roughnessFactor = 0.65f;
                    PbrMaterial canopyTrim; canopyTrim.baseColorFactor = { 0.98f, 0.78f, 0.18f, 1.0f }; canopyTrim.roughnessFactor = 0.65f;
                    PbrMaterial lineMat;    lineMat.baseColorFactor    = { 0.90f, 0.92f, 0.96f, 1.0f }; lineMat.roughnessFactor    = 0.72f;
                    PbrMaterial toggleMat;  toggleMat.baseColorFactor  = { 1.00f, 0.76f, 0.06f, 1.0f }; toggleMat.roughnessFactor  = 0.45f;
                    // Curved 5-cell ram-air parachute canopy above player
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.68f, 0.24f, 1.58f) * XMMatrixTranslation(0.0f, 4.16f, -0.10f) * pBase, canopyMain, shadowPass);
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.26f, 0.22f, 1.52f) * XMMatrixRotationZ( 0.20f) * XMMatrixTranslation(-1.36f, 4.02f, -0.10f) * pBase, canopyTrim, shadowPass);
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.26f, 0.22f, 1.52f) * XMMatrixRotationZ(-0.20f) * XMMatrixTranslation( 1.36f, 4.02f, -0.10f) * pBase, canopyTrim, shadowPass);
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.96f, 0.20f, 1.44f) * XMMatrixRotationZ( 0.42f) * XMMatrixTranslation(-2.34f, 3.70f, -0.10f) * pBase, canopyMain, shadowPass);
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.96f, 0.20f, 1.44f) * XMMatrixRotationZ(-0.42f) * XMMatrixTranslation( 2.34f, 3.70f, -0.10f) * pBase, canopyMain, shadowPass);
                    // Two parallel shoulder-width thick dark vertical main risers straight UP from shoulders (x = +/-0.20, y = 1.48..2.05) + yellow/orange steering toggles at y = 1.72!
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.044f, 0.57f, 0.036f) * XMMatrixTranslation(-0.20f, 1.765f, 0.01f) * pBase, strapMat, shadowPass);
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.044f, 0.57f, 0.036f) * XMMatrixTranslation( 0.20f, 1.765f, 0.01f) * pBase, strapMat, shadowPass);
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.060f, 0.11f, 0.055f) * XMMatrixTranslation(-0.22f, 1.72f,  0.04f) * pBase, toggleMat, shadowPass);
                    DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.060f, 0.11f, 0.055f) * XMMatrixTranslation( 0.22f, 1.72f,  0.04f) * pBase, toggleMat, shadowPass);
                    // Thin white suspension lines fanning OUTWARD from top of left/right vertical risers (x = +/-0.20, y = 2.05) to left/right halves of canopy!
                    auto drawRiser = [&](XMFLOAT3 a, XMFLOAT3 b) {
                        float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
                        float len = std::max(0.05f, std::sqrt(dx * dx + dy * dy + dz * dz));
                        XMFLOAT3 mid = { (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f };
                        float tiltZ = -std::atan2(dx, std::max(0.01f, dy));
                        float tiltX =  std::atan2(dz, std::max(0.01f, dy));
                        DrawUnitBox(ctx, objectCB, fallbackWhite,
                            XMMatrixScaling(0.016f, len, 0.016f) * XMMatrixRotationX(tiltX) * XMMatrixRotationZ(tiltZ)
                            * XMMatrixTranslation(mid.x, mid.y, mid.z) * pBase, lineMat, shadowPass);
                    };
                    drawRiser({ -0.20f, 2.05f, 0.01f }, { -1.25f, 3.96f, -0.45f });
                    drawRiser({ -0.20f, 2.05f, 0.01f }, { -1.25f, 3.96f,  0.25f });
                    drawRiser({ -0.20f, 2.05f, 0.01f }, { -2.20f, 3.68f, -0.35f });
                    drawRiser({ -0.20f, 2.05f, 0.01f }, { -2.20f, 3.68f,  0.20f });
                    drawRiser({  0.20f, 2.05f, 0.01f }, {  1.25f, 3.96f, -0.45f });
                    drawRiser({  0.20f, 2.05f, 0.01f }, {  1.25f, 3.96f,  0.25f });
                    drawRiser({  0.20f, 2.05f, 0.01f }, {  2.20f, 3.68f, -0.35f });
                    drawRiser({  0.20f, 2.05f, 0.01f }, {  2.20f, 3.68f,  0.20f });
                }
            }

            // v3.0.0 audit fix: player box hats removed so the sculpted hair/head shows cleanly.

            // 3D Sculpted Leather Saddle (models/saddle.glb) seated flush on mounted owned dino's back (bareback rodeo has no saddle!)
            if (ridingOwned && !transparentPass)
            {
                const auto& rd = p.dinos[p.ridingDinoIdx];
                if (m_saddleModel.IsLoaded())
                {
                    float dinoH = gp.GetDinoEffectiveHeight(rd);
                    // v3.1.0 audit fix: apply per-species saddleScale from dinosaurs.json and drop the
                    // old 0.78 minimum clamp that swallowed small species (velociraptor, etc.).
                    float speciesSaddle = 1.0f;
                    if (rd.speciesIdx >= 0 && rd.speciesIdx < static_cast<int>(gp.species.size()))
                        speciesSaddle = gp.species[rd.speciesIdx].saddleScale;
                    float sScale = std::clamp(dinoH * 0.26f * speciesSaddle, 0.24f, 1.90f);
                    static const XMFLOAT4 kArmorTints[6] = {
                        { 1.00f, 1.00f, 1.00f, 1.0f }, // 0: Natural Leather
                        { 1.06f, 0.92f, 0.80f, 1.0f }, // 1: Leather Barding
                        { 0.82f, 0.86f, 0.92f, 1.0f }, // 2: Iron Plating
                        { 0.94f, 0.98f, 1.08f, 1.0f }, // 3: Steel Plating
                        { 0.72f, 0.94f, 1.18f, 1.0f }, // 4: Titanium
                        { 1.28f, 1.06f, 0.46f, 1.0f }  // 5: Apex Gold
                    };
                    XMFLOAT4 sTint = kArmorTints[std::clamp(rd.armorTier, 0, 5)];
                    XMMATRIX saddleW = XMMatrixScaling(sScale, sScale, sScale) * bank * XMMatrixRotationY(p.yaw)
                        * XMMatrixTranslation(saddlePos.x, saddlePos.y - 0.05f, saddlePos.z);
                    m_saddleModel.Draw(ctx, objectCB, boneCB, saddleW, fallbackWhite, shadowPass, false, sTint);
                }
                else
                {
                    PbrMaterial leatherMat;
                    leatherMat.baseColorFactor = { 0.38f, 0.21f, 0.10f, 1.0f };
                    leatherMat.roughnessFactor = 0.72f;
                    XMMATRIX seatW = XMMatrixScaling(0.88f, 0.22f, 1.08f) * bank * XMMatrixRotationY(p.yaw)
                        * XMMatrixTranslation(saddlePos.x, saddlePos.y + 0.07f, saddlePos.z);
                    DrawUnitBox(ctx, objectCB, fallbackWhite, seatW, leatherMat, shadowPass);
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
            if (d.knockedOut) continue;
            if (d.pos.y < -20.0f) continue; // v4.2.0 benched Pokemon-battle party members wait out of sight
            bool riddenHereEarly = (static_cast<int>(di) == p.ridingDinoIdx);
            bool isThisRiddenFlyer = (riddenHereEarly && sp.canFly);
            float effMoveSpeed = riddenHereEarly ? std::max(d.moveSpeed, p.moveSpeed) : d.moveSpeed;
            bool moving = (isThisRiddenFlyer && (p.isFlying || p.isMoving || effMoveSpeed > 0.15f)) || (!isThisRiddenFlyer && (effMoveSpeed > 0.15f || (riddenHereEarly && p.isMoving)));
            int anim;
            if (isThisRiddenFlyer)
            {
                // New flyer rigs only have Glide/Flap/Bank (no "idle"): flap when thrusting/climbing, glide when soaring.
                const bool gliding = (p.glideBlend >= 0.5f) && (p.flapAmp < 0.6f);
                anim = mdl->FindAnimation(gliding ? "glide" : "flap");
                if (anim < 0) anim = mdl->FindAnimation("flap");
            }
            else if (sp.canFly)
            {
                anim = moving ? mdl->FindAnimation("flap") : mdl->FindAnimation("glide");
            }
            else
            {
                anim = moving ? mdl->FindAnimation(effMoveSpeed > 5.5f ? "run" : "walk") : mdl->FindAnimation("idle");
                if (anim < 0 && moving) anim = mdl->FindAnimation("walk");
            }
            float evalT = moving ? d.animTime : (anim >= 0 ? d.animTime : 0.0f);
            if (anim < 0) anim = mdl->FindAnimation("walk");
            mdl->UpdateAnimation(anim, evalT);
            if (isThisRiddenFlyer)
            {
                if (!p.isFlying && !moving)
                    mdl->ApplyFlyerGroundPose(false, p.flapPhase, d.animTime);
                else if (!p.isFlying)
                    mdl->ApplyFlyerGroundPose(true, p.flapPhase, d.animTime);
                else
                    mdl->ApplyFlyerWingPose(p.flapPhase + d.animTime * 4.2f, std::max(p.flapAmp, 0.42f), std::min(p.glideBlend, 0.65f), p.flightRoll, p.flightPitch, d.animTime);
            }
            else if (sp.canFly)
            {
                if (!moving)
                    mdl->ApplyFlyerGroundPose(false, 0.0f, d.animTime);
                else
                    mdl->ApplyFlyerWingPose(d.animTime * 5.0f, 0.85f, 0.15f, 0.0f, 0.0f, d.animTime);
            }
            float nativeH = std::max(mdl->GetHeight(), 0.1f);
            float sc = gp.GetDinoEffectiveHeight(d) / nativeH;
            XMFLOAT4 tint = { sp.tint.x, sp.tint.y, sp.tint.z, 1.0f };
            // v4.0.0: Evolution Stage visual progression (Juvenile -> Alpha warm bronze -> Apex golden crest sheen!)
            if (d.stage == 2)      { tint.x *= 1.12f; tint.y *= 1.05f; tint.z *= 0.92f; } // Alpha
            else if (d.stage >= 3) { tint.x *= 1.24f; tint.y *= 1.12f; tint.z *= 0.84f; } // Apex
            if (d.armorTier > 0)   { tint.x *= 1.06f; tint.y *= 1.03f; tint.z *= 0.97f; }
            // v4.1.0: Idle breathing, head scan & tail sway on all ground dinosaurs so idle dinos never look frozen!
            if (!sp.canFly)
                mdl->ApplyDinoAmbientPose((gp.lastTimeOfDay * 3600.0f), static_cast<float>(di + pi * 7) * 1.618f, !gp.IsSpeciesCarnivore(d.speciesIdx), false, moving, effMoveSpeed);
            bool riddenHere = (static_cast<int>(di) == p.ridingDinoIdx);
            // v4.1.0: Strictly clamp dino roll & pitch so NO ground or flying dinosaur can ever 360-degree barrel-roll!
            float maxRoll  = sp.canFly ? 0.52f : 0.10f;
            float maxPitch = sp.canFly ? 0.45f : 0.10f;
            float bankRoll  = riddenHere ? std::clamp(p.flightRoll,  -maxRoll,  maxRoll)  : 0.0f;
            float bankPitch = riddenHere ? std::clamp(p.flightPitch, -maxPitch, maxPitch) : 0.0f;
            float flinch = (d.hitFlashTimer > 0.0f) ? (std::sin(d.hitFlashTimer * 36.0f) * 0.10f * std::clamp(d.hitFlashTimer / 0.35f, 0.0f, 1.0f)) : 0.0f;
            XMMATRIX bank = XMMatrixRotationZ(std::clamp(bankRoll + flinch, -maxRoll - 0.10f, maxRoll + 0.10f)) * XMMatrixRotationX(std::clamp(bankPitch - std::fabs(flinch) * 0.4f, -maxPitch - 0.08f, maxPitch + 0.08f));
            float liftY = (sp.canFly && !(riddenHere && p.isFlying) && d.pos.y <= physics::GetTerrainHeight(d.pos.x, d.pos.z) + 0.6f) ? 0.42f : 0.0f;
            if (riddenHere && sp.canFly && !p.isFlying) liftY = 0.42f;
            XMMATRIX w = XMMatrixScaling(sc, sc, sc) * bank * XMMatrixRotationY(d.yaw) * XMMatrixTranslation(d.pos.x, d.pos.y + liftY, d.pos.z);
            mdl->Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, tint, nullptr, 3); // surfaceType=3 DinoSkin!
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
                mdl->Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, { 1.18f, 0.76f, 0.74f, 1.0f }, nullptr, 3);
            }
        }
    }

    // v4.2.0 Pokemon-Style Dino Battle: raised trainer platforms, rival trainer, armor, mounted weapons, FX
    DrawPokemonArenaBattle(ctx, objectCB, boneCB, fallbackWhite, gp, shadowPass, transparentPass);

    // 7. Combat & Destruction VFX: Flying 3D RPG Rockets & Directional Metallic Sparks (Muzzle flashes & thin tracers render semi-transparently below!)
    if (!shadowPass && !transparentPass)
    {
        for (const auto& bt : gp.bulletTracers)
        {
            if (!bt.isRocket) continue;
            PbrMaterial rktMat; rktMat.baseColorFactor = { 0.22f, 0.26f, 0.20f, 1.0f }; rktMat.metallicFactor = 0.65f; rktMat.roughnessFactor = 0.35f;
            float yaw = std::atan2(bt.vel.x, bt.vel.z);
            DrawUnitBox(ctx, objectCB, fallbackWhite,
                XMMatrixScaling(0.11f, 0.11f, 0.58f) * XMMatrixRotationY(yaw) * XMMatrixTranslation(bt.pos.x, bt.pos.y, bt.pos.z),
                rktMat, false);
        }

        // Directional elongated sparks & concrete debris chips (no flat white circles/cubes!)
        for (const auto& sp : gp.impactSparks)
        {
            PbrMaterial spMat; spMat.baseColorFactor = sp.color; spMat.emissiveBoost = 3.8f;
            float syaw = std::atan2(sp.vel.x, sp.vel.z);
            float sLen = std::clamp(std::sqrt(sp.vel.x * sp.vel.x + sp.vel.z * sp.vel.z) * 0.035f, 0.05f, 0.26f);
            float sThk = std::clamp(sp.size * 0.45f, 0.018f, 0.055f);
            DrawUnitBox(ctx, objectCB, fallbackWhite,
                XMMatrixScaling(sThk, sThk, sLen) * XMMatrixRotationY(syaw) * XMMatrixTranslation(sp.pos.x, sp.pos.y, sp.pos.z),
                spMat, false);
        }
    }

    // 7. v3.0 Transparent Pass: Multi-Material Vehicle Tinted Glass + Soft Ground Contact Shadows + Soft Billowing Smoke/Fire/Dust Billboards (ZERO CUBE SMOKE!)
    if (!shadowPass && transparentPass)
    {
        // Vehicle transparent tinted glass windows & soft radial ground contact shadows
        for (const auto& v : gp.vehicles)
        {
            if (VehicleBeyondCullDistance(cc, v.pos, false)) continue;
            DrawDetailedVehicle(ctx, objectCB, boneCB, carDamageCB, fallbackWhite, v.pos, v.yaw, v.wheelSpin, v.tint, v.isPolice, v.sirenPhase, false, true, v.kind, v.speed, v.steerAngle, &v);
        }

        // Soft ground contact shadows under active players, pedestrians & wild dinosaurs
        if (m_contactShadowSRV)
        {
            for (int pi = 0; pi < activePlayers; ++pi)
            {
                const auto& p = gp.players[pi];
                if (p.drivingVehicleIdx >= 0 || p.isFlying) continue;
                float gy = physics::GetSurfaceHeight(p.pos.x, p.pos.z, p.pos.y);
                XMMATRIX shW = XMMatrixScaling(1.25f, 1.25f, 1.0f) * XMMatrixRotationX(1.570796f) * XMMatrixTranslation(p.pos.x, gy + 0.022f, p.pos.z);
                DrawTexturedQuad(ctx, objectCB, m_contactShadowSRV.Get(), fallbackWhite, shW, { 1.0f, 1.0f, 1.0f, 0.58f });
            }
            for (const auto& wd : gp.wildDinos)
            {
                if (wd.tamed || wd.hp <= 0.0f) continue;
                float gy = physics::GetSurfaceHeight(wd.pos.x, wd.pos.z, wd.pos.y);
                XMMATRIX shW = XMMatrixScaling(3.2f, 4.4f, 1.0f) * XMMatrixRotationX(1.570796f) * XMMatrixRotationY(wd.yaw) * XMMatrixTranslation(wd.pos.x, gy + 0.022f, wd.pos.z);
                DrawTexturedQuad(ctx, objectCB, m_contactShadowSRV.Get(), fallbackWhite, shW, { 1.0f, 1.0f, 1.0f, 0.62f });
            }
            for (int pi = 0; pi < activePlayers; ++pi)
            {
                const auto& p = gp.players[pi];
                for (size_t di = 0; di < p.dinos.size(); ++di)
                {
                    const auto& od = p.dinos[di];
                    if (od.isEgg || od.knockedOut || od.hp <= 0.0f) continue;
                    bool isRiddenFlyer = (static_cast<int>(di) == p.ridingDinoIdx && p.isFlying);
                    if (isRiddenFlyer) continue;
                    float gy = physics::GetSurfaceHeight(od.pos.x, od.pos.z, od.pos.y);
                    float stageScale = 0.72f + 0.24f * static_cast<float>(std::clamp(od.stage, 0, 3));
                    XMMATRIX shW = XMMatrixScaling(2.6f * stageScale, 3.6f * stageScale, 1.0f) * XMMatrixRotationX(1.570796f) * XMMatrixRotationY(od.yaw) * XMMatrixTranslation(od.pos.x, gy + 0.022f, od.pos.z);
                    DrawTexturedQuad(ctx, objectCB, m_contactShadowSRV.Get(), fallbackWhite, shW, { 1.0f, 1.0f, 1.0f, 0.60f });
                }
            }
            for (const auto& ped : gp.pedestrians)
            {
                if (ped.state == PedState::KnockedOut || ped.eatenTimer > 0.0f) continue;
                // Polish: cull pedestrian contact shadows farther than 85 m from every active
                // player (4P split-screen GPU budget) without dropping shadows near other players.
                if (!IsInViewCone(cc, ped.pos, splitN >= 2 ? 48.0f : 65.0f, 10.0f)) continue;
                float gy = physics::GetSurfaceHeight(ped.pos.x, ped.pos.z, ped.pos.y);
                XMMATRIX shW = XMMatrixScaling(1.15f, 1.15f, 1.0f) * XMMatrixRotationX(1.570796f) * XMMatrixTranslation(ped.pos.x, gy + 0.022f, ped.pos.z);
                DrawTexturedQuad(ctx, objectCB, m_contactShadowSRV.Get(), fallbackWhite, shW, { 1.0f, 1.0f, 1.0f, 0.52f });
            }
            // v4.3.0: Ground contact shadows under ALL vehicles & police units!
            for (const auto& v : gp.vehicles)
            {
                if (!IsInViewCone(cc, v.pos, splitN >= 2 ? 75.0f : 115.0f, 12.0f)) continue;
                float gy = physics::GetSurfaceHeight(v.pos.x, v.pos.z, v.pos.y);
                XMMATRIX shW = XMMatrixScaling(v.halfW * 2.55f, v.halfL * 2.45f, 1.0f) * XMMatrixRotationX(1.570796f) * XMMatrixRotationY(v.yaw) * XMMatrixTranslation(v.pos.x, gy + 0.022f, v.pos.z);
                DrawTexturedQuad(ctx, objectCB, m_contactShadowSRV.Get(), fallbackWhite, shW, { 1.0f, 1.0f, 1.0f, 0.68f });
            }
            for (const auto& pu : gp.policeUnits)
            {
                if (!IsInViewCone(cc, pu.pos, splitN >= 2 ? 65.0f : 95.0f, 10.0f)) continue;
                float gy = physics::GetSurfaceHeight(pu.pos.x, pu.pos.z, pu.pos.y);
                float sx = pu.isCruiser ? 2.5f : 1.15f;
                float sz = pu.isCruiser ? 5.2f : 1.15f;
                XMMATRIX shW = XMMatrixScaling(sx, sz, 1.0f) * XMMatrixRotationX(1.570796f) * XMMatrixRotationY(pu.yaw) * XMMatrixTranslation(pu.pos.x, gy + 0.022f, pu.pos.z);
                DrawTexturedQuad(ctx, objectCB, m_contactShadowSRV.Get(), fallbackWhite, shW, { 1.0f, 1.0f, 1.0f, pu.isCruiser ? 0.68f : 0.54f });
            }
        }

        // Camera-facing soft wispy smoke/tire-smoke/exhaust/fire/muzzle billboards & sleek golden-white tracers (ZERO cubes!)
        XMFLOAT3 refCam = cc.camPos;
        float refYaw = std::atan2(cc.camFwdXZ.x, cc.camFwdXZ.y);
        auto drawSmokePuff = [&](const XMFLOAT3& pos, float sz, const XMFLOAT4& col, float emBoost, float spin) {
            float dx = refCam.x - pos.x, dz = refCam.z - pos.z;
            float billYaw = (dx * dx + dz * dz > 0.01f) ? std::atan2(dx, dz) : refYaw;
            XMMATRIX w1 = XMMatrixScaling(sz, sz, 1.0f) * XMMatrixRotationZ(spin) * XMMatrixRotationY(billYaw) * XMMatrixTranslation(pos.x, pos.y, pos.z);
            XMMATRIX w2 = XMMatrixScaling(sz * 0.92f, sz * 0.92f, 1.0f) * XMMatrixRotationZ(-spin * 0.7f) * XMMatrixRotationY(billYaw + 1.05f) * XMMatrixTranslation(pos.x, pos.y, pos.z);
            DrawTexturedQuad(ctx, objectCB, m_smokeSRV.Get(), fallbackWhite, w1, col, emBoost);
            DrawTexturedQuad(ctx, objectCB, m_smokeSRV.Get(), fallbackWhite, w2, { col.x, col.y, col.z, col.w * 0.65f }, emBoost);
        };

        // v3.3.0: Layered fiery muzzle flash burst (white-hot core + warm orange-amber star flare)
        for (const auto& mf : gp.muzzleFlashes)
        {
            if (!IsInViewCone(cc, mf.pos, 95.0f, 8.0f)) continue;
            float coreSz = mf.size * 0.65f;
            float outerSz = mf.size * 1.45f;
            drawSmokePuff(mf.pos, outerSz, { 1.0f, 0.56f, 0.14f, 0.85f }, 5.5f, mf.life * 45.0f);
            drawSmokePuff(mf.pos, coreSz,  { 1.0f, 0.96f, 0.82f, 0.95f }, 8.5f, -mf.life * 32.0f);
        }

        // v3.3.0: Sleek, fast, semi-transparent golden-white tracer streaks (replaces thick slow white cylinders!)
        for (const auto& bt : gp.bulletTracers)
        {
            if (bt.isRocket)
            {
                drawSmokePuff(bt.pos, 0.55f, { 1.0f, 0.68f, 0.22f, 0.85f }, 5.2f, bt.life * 20.0f);
                continue;
            }
            if (!IsInViewCone(cc, bt.pos, 140.0f, 10.0f)) continue;
            float yaw = std::atan2(bt.vel.x, bt.vel.z);
            float hLen = std::sqrt(bt.vel.x * bt.vel.x + bt.vel.z * bt.vel.z);
            float pitch = -std::atan2(bt.vel.y, std::max(hLen, 0.01f));
            float streakLen = std::clamp(bt.length * 1.65f, 1.4f, 4.8f);
            float streakW   = 0.028f;
            XMMATRIX trRot = XMMatrixRotationX(pitch) * XMMatrixRotationY(yaw) * XMMatrixTranslation(bt.pos.x, bt.pos.y, bt.pos.z);
            // Crossed 2-plane thin glowing streak visible from all angles
            DrawTexturedQuad(ctx, objectCB, fallbackWhite, fallbackWhite,
                XMMatrixScaling(streakW, streakLen, 1.0f) * XMMatrixRotationX(1.570796f) * trRot,
                { 1.0f, 0.92f, 0.64f, 0.78f }, 6.5f);
            DrawTexturedQuad(ctx, objectCB, fallbackWhite, fallbackWhite,
                XMMatrixScaling(streakW, streakLen, 1.0f) * XMMatrixRotationX(1.570796f) * XMMatrixRotationZ(1.570796f) * trRot,
                { 1.0f, 0.84f, 0.42f, 0.62f }, 5.2f);
        }

        // Subtle soft ground decals (zero red cubes!)
        if (m_contactShadowSRV && gp.userGoreEffects)
        {
            for (const auto& bd : gp.bloodDecals)
            {
                if (!IsInViewCone(cc, bd.pos, 48.0f, 8.0f)) continue;
                float r = bd.radius * std::clamp(bd.life / 4.0f, 0.25f, 1.0f);
                XMMATRIX dw = XMMatrixScaling(r * 1.6f, r * 1.6f, 1.0f) * XMMatrixRotationX(1.570796f) * XMMatrixTranslation(bd.pos.x, bd.pos.y + 0.03f, bd.pos.z);
                DrawTexturedQuad(ctx, objectCB, m_contactShadowSRV.Get(), fallbackWhite, dw, { 0.36f, 0.03f, 0.03f, 0.42f });
            }
        }

        for (size_t di = 0; di < gp.dustPlumes.size(); ++di)
        {
            const auto& dp = gp.dustPlumes[di];
            if (!IsInViewCone(cc, dp.pos, 110.0f, 10.0f)) continue;
            float lifeK = std::clamp(dp.life / 1.15f, 0.0f, 1.0f);
            float expand = 1.0f + (1.0f - lifeK) * 1.45f;
            float sz = std::max(0.45f, dp.size * 2.15f * expand);
            float alpha = std::clamp(lifeK * 0.68f, 0.0f, 0.68f);
            float spin = static_cast<float>(di) * 0.85f + (1.0f - lifeK) * 1.2f;
            drawSmokePuff(dp.pos, sz, { 0.84f, 0.83f, 0.80f, alpha }, 0.0f, spin);
        }

        // v3.3.0: Multi-layered fiery explosions (incandescent white-yellow flash core + orange fireball + rising dark smoke)
        for (size_t ei = 0; ei < gp.explosions.size(); ++ei)
        {
            const auto& ex = gp.explosions[ei];
            if (m_contactShadowSRV)
            {
                float sgy = physics::GetSurfaceHeight(ex.pos.x, ex.pos.z, ex.pos.y);
                float sr = std::clamp(ex.maxRadius * 0.55f, 2.2f, 6.8f);
                float sa = std::clamp(1.0f - (ex.age / std::max(0.1f, ex.maxAge)) * 0.45f, 0.25f, 0.78f);
                XMMATRIX scW = XMMatrixScaling(sr, sr, 1.0f) * XMMatrixRotationX(1.570796f) * XMMatrixTranslation(ex.pos.x, sgy + 0.018f, ex.pos.z);
                DrawTexturedQuad(ctx, objectCB, m_contactShadowSRV.Get(), fallbackWhite, scW, { 0.08f, 0.07f, 0.06f, sa });
            }
            float t = std::clamp(ex.age / std::max(ex.maxAge, 0.1f), 0.0f, 1.0f);
            float r = ex.maxRadius * (0.55f + t * 1.35f);
            float fade = std::clamp(1.0f - t, 0.0f, 1.0f);
            if (t < 0.28f)
            {
                float coreF = 1.0f - (t / 0.28f);
                drawSmokePuff({ ex.pos.x, ex.pos.y + r * 0.28f, ex.pos.z }, r * 1.45f, { 1.0f, 0.96f, 0.78f, coreF * 0.96f }, 9.0f, t * 3.8f);
            }
            if (t < 0.58f)
                drawSmokePuff({ ex.pos.x, ex.pos.y + r * 0.38f, ex.pos.z }, r * 2.25f, { 1.0f, 0.52f, 0.12f, fade * 0.92f }, 4.6f, t * 2.4f);
            drawSmokePuff({ ex.pos.x, ex.pos.y + r * (0.50f + t * 0.75f), ex.pos.z }, r * 2.85f, { 0.22f, 0.20f, 0.19f, fade * 0.82f }, 0.0f, -t * 1.6f);
        }
    }
}


// v4.2.0 Pokemon-Style Dinosaur Arena Battle visuals: raised trainer platforms (only while the
// Pokemon-style battle is active, so Classic Arena stays untouched), AI rival trainer, AI rival
// dinosaurs, fitted armor shells, mounted weapons, projectiles and summon beams.
void CityWorld::DrawPokemonArenaBattle(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    ID3D11Buffer* boneCB,
    ID3D11ShaderResourceView* fallbackWhite,
    const GameplayState& gp,
    bool shadowPass,
    bool transparentPass)
{
    if (!gp.pk.active) return;
    const float ax = GameplayState::ARENA_INST_X, az = GameplayState::ARENA_INST_Z;
    const float deckY = GameplayState::PK_PLATFORM_DECK_Y;

    auto box = [&](StaticMatBucket b, float cx, float cy, float cz, float sx, float sy, float sz, const XMFLOAT4* tint = nullptr) {
        PbrMaterial m = m_materials[static_cast<int>(b)];
        if (tint) m.baseColorFactor = *tint;
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(sx, sy, sz) * XMMatrixTranslation(cx, cy, cz), m, shadowPass);
    };

    if (!transparentPass)
    {
        const XMFLOAT4 steelTint = { 0.62f, 0.65f, 0.70f, 1.0f };
        const XMFLOAT4 darkSteel = { 0.30f, 0.32f, 0.36f, 1.0f };
        for (int s = 0; s < 2; ++s)
        {
            const float sx = (s == 0) ? -1.0f : 1.0f;
            const float px = ax + sx * GameplayState::PK_PLATFORM_OFFSET_X;
            const float hx = GameplayState::PK_PLATFORM_HALF_X;
            const float hz = GameplayState::PK_PLATFORM_HALF_Z;
            // Concrete pier + deck slab with steel edge trim
            box(StaticMatBucket::Concrete, px, (deckY - 0.35f) * 0.5f, az, hx * 1.55f, deckY - 0.35f, hz * 1.55f);
            box(StaticMatBucket::Concrete, px, deckY - 0.18f, az, hx * 2.0f, 0.36f, hz * 2.0f);
            box(StaticMatBucket::MetalWarehouse, px, deckY - 0.40f, az, hx * 2.04f, 0.12f, hz * 2.04f, &darkSteel);
            // Painted trainer box on the deck (team colors: blue west, red east)
            const XMFLOAT4 paint = (s == 0) ? XMFLOAT4{ 0.12f, 0.32f, 0.78f, 1.0f } : XMFLOAT4{ 0.78f, 0.16f, 0.12f, 1.0f };
            box(StaticMatBucket::PaintWhite, px, deckY + 0.012f, az, hx * 1.25f, 0.02f, hz * 1.15f, &paint);
            const XMFLOAT4 white = { 0.92f, 0.92f, 0.90f, 1.0f };
            box(StaticMatBucket::PaintWhite, px - sx * hx * 0.62f, deckY + 0.02f, az, 0.18f, 0.02f, hz * 1.15f, &white);
            // Railings on the arena-facing edge and both sides (posts + two rails)
            const float innerX = px - sx * (hx - 0.15f);
            for (int k = -4; k <= 4; ++k)
            {
                float pz = az + k * (hz / 4.0f);
                box(StaticMatBucket::MetalWarehouse, innerX, deckY + 0.55f, pz, 0.10f, 1.10f, 0.10f, &steelTint);
            }
            box(StaticMatBucket::MetalWarehouse, innerX, deckY + 1.08f, az, 0.12f, 0.08f, hz * 2.0f, &steelTint);
            box(StaticMatBucket::MetalWarehouse, innerX, deckY + 0.58f, az, 0.08f, 0.06f, hz * 2.0f, &steelTint);
            for (int side = -1; side <= 1; side += 2)
            {
                float pz = az + side * (hz - 0.15f);
                for (int k = 0; k <= 4; ++k)
                {
                    float qx = px - sx * hx + sx * k * (hx * 2.0f / 4.0f);
                    box(StaticMatBucket::MetalWarehouse, qx, deckY + 0.55f, pz, 0.10f, 1.10f, 0.10f, &steelTint);
                }
                box(StaticMatBucket::MetalWarehouse, px, deckY + 1.08f, pz, hx * 2.0f, 0.08f, 0.12f, &steelTint);
                box(StaticMatBucket::MetalWarehouse, px, deckY + 0.58f, pz, hx * 2.0f, 0.06f, 0.08f, &steelTint);
            }
            // Stairway on the outer side (toward the stadium wall), 11 steps down to the floor
            const float outerX = px + sx * hx;
            const int steps = 11;
            for (int k = 0; k < steps; ++k)
            {
                float h = deckY * (1.0f - static_cast<float>(k) / steps);
                float qx = outerX + sx * (0.25f + k * 0.42f);
                box(StaticMatBucket::Concrete, qx, h * 0.5f, az, 0.44f, h, 3.2f);
            }
            for (int side = -1; side <= 1; side += 2)
            {
                float pz = az + side * 1.7f;
                for (int k = 0; k < steps; k += 2)
                {
                    float h = deckY * (1.0f - static_cast<float>(k) / steps);
                    float qx = outerX + sx * (0.25f + k * 0.42f);
                    box(StaticMatBucket::MetalWarehouse, qx, h + 0.5f, pz, 0.08f, 1.0f, 0.08f, &steelTint);
                }
            }
            // Stadium light poles flanking each platform, with glowing lamp heads aimed at the floor
            for (int side = -1; side <= 1; side += 2)
            {
                float lx = px + sx * (hx + 1.2f);
                float lz = az + side * (hz + 2.2f);
                box(StaticMatBucket::LampPole, lx, 9.0f, lz, 0.45f, 18.0f, 0.45f);
                box(StaticMatBucket::MetalWarehouse, lx - sx * 0.6f, 18.0f, lz, 1.8f, 0.9f, 1.2f, &darkSteel);
                PbrMaterial glow = m_materials[static_cast<int>(StaticMatBucket::LampGlow)];
                glow.emissiveBoost = 3.0f;
                DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(1.5f, 0.7f, 1.0f) * XMMatrixTranslation(lx - sx * 0.9f, 17.8f, lz), glow, shadowPass);
            }
        }
    }

    // Trainers: AI rival trainer on its platform (human trainers are drawn as players).
    for (int s = 0; s < 2; ++s)
    {
        const PkBattleSide& side = gp.pk.sides[s];
        if (side.trainerPlayer < 0 && m_citizenModels[1].IsLoaded() && !transparentPass)
        {
            GltfModel& tm = m_citizenModels[1];
            int idle = m_citizenIdle[1] >= 0 ? m_citizenIdle[1] : 0;
            tm.UpdateAnimation(idle, side.trainerAnim);
            XMMATRIX w = XMMatrixRotationY(side.trainerYaw) * XMMatrixTranslation(side.trainerPos.x, side.trainerPos.y, side.trainerPos.z);
            tm.Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, false, { 1.0f, 0.92f, 0.86f, 1.0f });
        }
    }

    auto armorKey = [&](int speciesIdx, int tier) -> std::string {
        if (tier <= 0 || gp.species.empty()) return "";
        const std::string& path = gp.species[std::clamp(speciesIdx, 0, static_cast<int>(gp.species.size()) - 1)].modelRelPath;
        size_t a = path.find_last_of('/');
        std::string base = (a == std::string::npos) ? path : path.substr(a + 1);
        size_t dot = base.find_last_of('.');
        if (dot != std::string::npos) base = base.substr(0, dot);
        return base + "_t" + std::to_string(std::clamp(tier, 1, 3));
    };

    auto drawBattleDino = [&](const PkBattleDino& b, int side, bool drawBody) {
        GltfModel* mdl = GetSpeciesModel(gp, b.speciesIdx);
        if (!mdl || !mdl->IsLoaded()) return;
        const auto& sp = gp.species[std::clamp(b.speciesIdx, 0, static_cast<int>(gp.species.size()) - 1)];
        int anim = mdl->FindAnimation(b.lunge > 0.05f ? "run" : (b.roarPose > 0.05f ? "roar" : "idle"));
        if (anim < 0) anim = mdl->FindAnimation("idle");
        mdl->UpdateAnimation(anim, b.animTime);
        float stageScale = 1.0f;
        if (!gp.stages.empty()) stageScale = gp.stages[std::clamp(b.stage, 0, static_cast<int>(gp.stages.size()) - 1)].scaleMul;
        float nativeH = std::max(mdl->GetHeight(), 0.1f);
        float sc = sp.targetHeight * stageScale / nativeH;
        float dir = (side == 0) ? 1.0f : -1.0f;
        float lx = b.pos.x + dir * b.lunge * 5.0f;
        float lift = sp.canFly ? 0.42f : 0.0f;
        float flinch = b.hitReact * 0.12f * std::sin(b.hitReact * 30.0f);
        float summonScale = (b.summonFx > 0.0f) ? std::max(0.05f, 1.0f - b.summonFx) : 1.0f;
        XMMATRIX w = XMMatrixScaling(sc * summonScale, sc * summonScale, sc * summonScale) * XMMatrixRotationZ(flinch) * XMMatrixRotationY(b.yaw)
            * XMMatrixTranslation(lx, b.pos.y + lift, b.pos.z);
        if (drawBody)
            mdl->Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, transparentPass, { sp.tint.x, sp.tint.y, sp.tint.z, 1.0f }, nullptr, 3);
        if (transparentPass) return;
        // Fitted armor shell (same local space and transform as the dinosaur model)
        if (b.armor > 0 && summonScale > 0.98f)
        {
            auto it = m_dinoArmorModels.find(armorKey(b.speciesIdx, b.armor));
            if (it != m_dinoArmorModels.end() && it->second && it->second->IsLoaded())
                it->second->Draw(ctx, objectCB, boneCB, w, fallbackWhite, shadowPass, false, { 1, 1, 1, 1 });
        }
        // Dino-mounted weapon on the armored back, aligned to the saddle mount point
        if (summonScale > 0.98f)
        {
            OwnedDino tmp;
            tmp.speciesIdx = b.speciesIdx;
            tmp.stage = b.stage;
            tmp.pos = { lx, b.pos.y + lift, b.pos.z };
            tmp.yaw = b.yaw;
            XMFLOAT3 seat = gp.GetDinoSaddleWorldPos(tmp);
            float dinoH = sp.targetHeight * stageScale;
            float wScale = std::clamp(dinoH * 0.55f, 0.6f, 4.0f);
            float recoil = b.recoilFx * 0.25f * wScale;
            float fx = std::sin(b.yaw), fz = std::cos(b.yaw);
            int wk = std::clamp(b.weapon, 0, 3);
            auto place = [&](GltfModel& gun, float lateral, float up, float scaleMul, const XMFLOAT4& tint) {
                if (!gun.IsLoaded()) return;
                float rx = std::cos(b.yaw), rz = -std::sin(b.yaw);
                XMMATRIX gw = XMMatrixScaling(wScale * scaleMul, wScale * scaleMul, wScale * scaleMul) * XMMatrixRotationY(b.yaw)
                    * XMMatrixTranslation(seat.x + rx * lateral - fx * recoil, seat.y + up, seat.z + rz * lateral - fz * recoil);
                gun.Draw(ctx, objectCB, boneCB, gw, fallbackWhite, shadowPass, false, tint);
            };
            // Seat the weapon's lowest point on the back armor. Offsets are metres from the
            // rider saddle down to the armor surface (adult scale), indexed by species.
            // T-rex and triceratops match the seated preview mounts.
            static const float kMountUpFromSaddle[15] = {
                -0.106f, // brachiosaurus
                -0.862f, // trex (preview seated)
                -0.590f, // triceratops (preview seated)
                -0.561f, // velociraptor
                -0.848f, // stegosaurus
                 0.434f, // pteranodon
                -1.022f, // spinosaurus (trex model, scaled)
                -0.575f, // ankylosaurus
                -0.671f, // parasaurolophus (triceratops model, scaled)
                 0.179f, // dilophosaurus
                -0.483f, // carnotaurus
                 0.151f, // pachycephalosaurus
                 0.247f, // allosaurus
                 0.245f, // diplodocus
                 0.668f  // quetzalcoatlus
            };
            int spMount = std::clamp(b.speciesIdx, 0, 14);
            float seatUp = kMountUpFromSaddle[spMount] * stageScale;
            if (wk == 0) place(const_cast<GltfModel&>(m_gunModels[3]), 0.0f, seatUp, 1.3f, { 0.9f, 0.92f, 0.95f, 1 });
            else if (wk == 1)
            {
                // Dual rifles sit side by side on the armor spine, not out past the flanks.
                place(const_cast<GltfModel&>(m_gunModels[2]), 0.13f * wScale, seatUp, 1.0f, { 0.85f, 0.88f, 0.92f, 1 });
                place(const_cast<GltfModel&>(m_gunModels[2]), -0.13f * wScale, seatUp, 1.0f, { 0.85f, 0.88f, 0.92f, 1 });
            }
            else if (wk == 2) place(const_cast<GltfModel&>(m_gunModels[4]), 0.0f, seatUp, 1.1f, { 0.55f, 0.85f, 1.25f, 1 });
            else place(const_cast<GltfModel&>(m_gunModels[4]), 0.0f, seatUp, 1.45f, { 1.15f, 0.65f, 1.25f, 1 });
        }
    };

    for (int s = 0; s < 2; ++s)
    {
        const PkBattleSide& side = gp.pk.sides[s];
        if (side.team.empty()) continue;
        int ai = std::clamp(side.active, 0, static_cast<int>(side.team.size()) - 1);
        const PkBattleDino& b = side.team[ai];
        if (b.fainted) continue;
        // Human-owned active dinos are drawn by the owned-dino loop; add armor/weapons only.
        drawBattleDino(b, s, b.ownerPlayer < 0);
    }

    if (transparentPass || shadowPass) return;

    // Mounted-weapon projectile (glowing bolt / shell)
    if (gp.pk.proj.active)
    {
        PbrMaterial pm = m_materials[static_cast<int>(StaticMatBucket::LampGlow)];
        pm.emissiveBoost = 4.0f;
        pm.baseColorFactor = (gp.pk.proj.kind == 2) ? XMFLOAT4{ 0.45f, 0.75f, 1.0f, 1.0f } : (gp.pk.proj.kind == 3 ? XMFLOAT4{ 0.95f, 0.35f, 1.0f, 1.0f } : XMFLOAT4{ 1.0f, 0.85f, 0.35f, 1.0f });
        float len = (gp.pk.proj.kind == 3) ? 0.9f : 1.6f;
        float yaw = std::atan2(gp.pk.proj.vel.x, gp.pk.proj.vel.z);
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(0.22f, 0.22f, len) * XMMatrixRotationY(yaw) * XMMatrixTranslation(gp.pk.proj.pos.x, gp.pk.proj.pos.y, gp.pk.proj.pos.z), pm, false);
    }
    // Summon beams from the trainer platform down to the newly sent-out dinosaur
    for (int s = 0; s < 2; ++s)
    {
        const PkBattleSide& side = gp.pk.sides[s];
        if (side.team.empty()) continue;
        const PkBattleDino& b = side.team[std::clamp(side.active, 0, static_cast<int>(side.team.size()) - 1)];
        if (b.summonFx <= 0.0f) continue;
        PbrMaterial beam = m_materials[static_cast<int>(StaticMatBucket::LampGlow)];
        beam.emissiveBoost = 3.5f;
        beam.baseColorFactor = (s == 0) ? XMFLOAT4{ 0.35f, 0.65f, 1.0f, 0.6f } : XMFLOAT4{ 1.0f, 0.40f, 0.35f, 0.6f };
        float r = 0.35f + (1.0f - b.summonFx) * 0.6f;
        DrawUnitBox(ctx, objectCB, fallbackWhite, XMMatrixScaling(r, 7.0f * b.summonFx, r) * XMMatrixTranslation(b.home.x, 3.5f * b.summonFx, b.home.z), beam, false);
    }
}
