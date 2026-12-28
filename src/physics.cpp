#include "physics.h"
#include <algorithm>
#include <cmath>

namespace physics
{
    static inline bool ResolveCircleVsAABBsImpl(XMFLOAT3& pos, float radius, const std::vector<AABB>& colliders, XMFLOAT3* outNormal)
    {
        bool hit = false;
        XMFLOAT3 bestNormal = { 0.0f, 0.0f, 1.0f };
        for (int iter = 0; iter < 3; ++iter)
        {
            bool iterHit = false;
            for (const auto& b : colliders)
            {
                // Standing on top of or flying above this building's roof -> never block horizontally!
                if (pos.y >= b.maxPt.y - 0.65f) continue;

                float cx = std::clamp(pos.x, b.minPt.x, b.maxPt.x);
                float cz = std::clamp(pos.z, b.minPt.z, b.maxPt.z);
                float dx = pos.x - cx;
                float dz = pos.z - cz;
                float d2 = dx * dx + dz * dz;
                if (d2 < radius * radius)
                {
                    if (d2 > 1e-6f)
                    {
                        float d = std::sqrt(d2);
                        float nx = dx / d;
                        float nz = dz / d;
                        float push = (radius - d) + 0.002f;
                        pos.x += nx * push;
                        pos.z += nz * push;
                        bestNormal = { nx, 0.0f, nz };
                    }
                    else
                    {
                        float left   = std::fabs(pos.x - b.minPt.x);
                        float right  = std::fabs(b.maxPt.x - pos.x);
                        float back   = std::fabs(pos.z - b.minPt.z);
                        float front  = std::fabs(b.maxPt.z - pos.z);
                        float m = std::min(std::min(left, right), std::min(back, front));
                        if (m == left)       { pos.x = b.minPt.x - radius - 0.002f; bestNormal = { -1.0f, 0.0f,  0.0f }; }
                        else if (m == right) { pos.x = b.maxPt.x + radius + 0.002f; bestNormal = {  1.0f, 0.0f,  0.0f }; }
                        else if (m == back)  { pos.z = b.minPt.z - radius - 0.002f; bestNormal = {  0.0f, 0.0f, -1.0f }; }
                        else                 { pos.z = b.maxPt.z + radius + 0.002f; bestNormal = {  0.0f, 0.0f,  1.0f }; }
                    }
                    hit = true;
                    iterHit = true;
                }
            }
            if (!iterHit) break;
        }
        if (hit && outNormal) *outNormal = bestNormal;
        return hit;
    }

    bool ResolveCircleVsAABBs(XMFLOAT3& pos, float radius, const std::vector<AABB>& colliders)
    {
        return ResolveCircleVsAABBsImpl(pos, radius, colliders, nullptr);
    }

    bool ResolveCircleVsAABBsNormal(XMFLOAT3& pos, float radius, const std::vector<AABB>& colliders, XMFLOAT3& outNormal)
    {
        return ResolveCircleVsAABBsImpl(pos, radius, colliders, &outNormal);
    }

    bool ResolveSweptCircleVsAABBs(const XMFLOAT3& oldPos, XMFLOAT3& newPos, float radius, const std::vector<AABB>& colliders, XMFLOAT3* outNormal)
    {
        float dx = newPos.x - oldPos.x;
        float dy = newPos.y - oldPos.y;
        float dz = newPos.z - oldPos.z;
        float dist = std::sqrt(dx * dx + dz * dz);
        float maxStep = std::min(0.65f, std::max(0.25f, radius * 0.50f));
        int steps = std::max(1, static_cast<int>(std::ceil(dist / maxStep)));
        steps = std::min(steps, 24);

        XMFLOAT3 cur = oldPos;
        bool anyHit = false;
        XMFLOAT3 lastNormal = { 0.0f, 0.0f, 1.0f };
        float stepX = dx / static_cast<float>(steps);
        float stepY = dy / static_cast<float>(steps);
        float stepZ = dz / static_cast<float>(steps);

        for (int s = 0; s < steps; ++s)
        {
            cur.x += stepX;
            cur.y += stepY;
            cur.z += stepZ;
            XMFLOAT3 n = { 0.0f, 0.0f, 1.0f };
            if (ResolveCircleVsAABBsImpl(cur, radius, colliders, &n))
            {
                anyHit = true;
                lastNormal = n;
                // Slide remaining velocity along wall tangent instead of tunneling through corners
                float dot = stepX * n.x + stepZ * n.z;
                if (dot < 0.0f)
                {
                    stepX -= n.x * dot;
                    stepZ -= n.z * dot;
                }
            }
        }
        newPos = cur;
        if (anyHit && outNormal) *outNormal = lastNormal;
        return anyHit;
    }

    float GetRoofSupportY(const XMFLOAT3& pos, float radius, float currentY, const std::vector<AABB>& colliders)
    {
        float supportY = 0.0f;
        float pad = std::max(0.15f, radius * 0.65f);
        for (const auto& b : colliders)
        {
            if (b.maxPt.y <= supportY) continue;
            if (pos.x + pad >= b.minPt.x && pos.x - pad <= b.maxPt.x &&
                pos.z + pad >= b.minPt.z && pos.z - pad <= b.maxPt.z)
            {
                // v4.5.0: Strict 0.52m max upward step-up tolerance (prevents sky-walking up walls off grass),
                // with NO upper altitude cap so high-speed falls & parachute landings onto rooftops NEVER tunnel!
                if (b.maxPt.y >= 1.8f && currentY >= b.maxPt.y - 0.52f)
                    supportY = b.maxPt.y;
            }
        }
        return supportY;
    }

    bool ResolveCircleVsOBB(XMFLOAT3& pos, float radius, const XMFLOAT3& obbCenter, float obbYaw, float halfW, float halfL, XMFLOAT2* outNormal, float* outPen)
    {
        float c = std::cos(obbYaw);
        float s = std::sin(obbYaw);
        // Forward = (sin(yaw), cos(yaw)), Right = (cos(yaw), -sin(yaw))
        float rx = pos.x - obbCenter.x;
        float rz = pos.z - obbCenter.z;
        float localRight = rx * c - rz * s;
        float localFwd   = rx * s + rz * c;

        float clRight = std::clamp(localRight, -halfW, halfW);
        float clFwd   = std::clamp(localFwd,   -halfL, halfL);
        float dR = localRight - clRight;
        float dF = localFwd   - clFwd;
        float d2 = dR * dR + dF * dF;
        if (d2 >= radius * radius) return false;

        float nR = 0.0f, nF = 0.0f, pen = 0.0f;
        if (d2 > 1e-6f)
        {
            float d = std::sqrt(d2);
            nR = dR / d;
            nF = dF / d;
            pen = (radius - d) + 0.002f;
        }
        else
        {
            float penR = halfW - std::fabs(localRight);
            float penF = halfL - std::fabs(localFwd);
            if (penR < penF)
            {
                nR = (localRight >= 0.0f) ? 1.0f : -1.0f;
                pen = penR + radius + 0.002f;
            }
            else
            {
                nF = (localFwd >= 0.0f) ? 1.0f : -1.0f;
                pen = penF + radius + 0.002f;
            }
        }
        // Transform local normal back to world XZ
        float wnx = nR * c + nF * s;
        float wnz = -nR * s + nF * c;
        pos.x += wnx * pen;
        pos.z += wnz * pen;
        if (outNormal) *outNormal = { wnx, wnz };
        if (outPen) *outPen = pen;
        return true;
    }

    bool ResolveCircleVsCircle(XMFLOAT3& posA, float radA, XMFLOAT3& posB, float radB, float weightA, float weightB, XMFLOAT2* outNormal)
    {
        float dx = posA.x - posB.x;
        float dz = posA.z - posB.z;
        float minD = radA + radB;
        float d2 = dx * dx + dz * dz;
        if (d2 >= minD * minD) return false;

        float nx = 1.0f, nz = 0.0f, d = 0.0f;
        if (d2 > 1e-6f)
        {
            d = std::sqrt(d2);
            nx = dx / d;
            nz = dz / d;
        }
        float pen = (minD - d) + 0.002f;
        float wSum = weightA + weightB;
        if (wSum <= 1e-6f) { weightA = 0.5f; weightB = 0.5f; wSum = 1.0f; }
        posA.x += nx * pen * (weightA / wSum);
        posA.z += nz * pen * (weightA / wSum);
        posB.x -= nx * pen * (weightB / wSum);
        posB.z -= nz * pen * (weightB / wSum);
        if (outNormal) *outNormal = { nx, nz };
        return true;
    }

    bool RaycastAABBs(const XMFLOAT3& origin, const XMFLOAT3& dir, float maxDist, const std::vector<AABB>& colliders, float& outT, XMFLOAT3& outHitPos, XMFLOAT3& outNormal)
    {
        float bestT = maxDist;
        bool hit = false;
        XMFLOAT3 bestN = { 0.0f, 1.0f, 0.0f };

        for (const auto& b : colliders)
        {
            float tmin = 0.0f, tmax = bestT;
            XMFLOAT3 nMin = { 0.0f, 1.0f, 0.0f };

            // X slab
            if (std::fabs(dir.x) < 1e-6f)
            {
                if (origin.x < b.minPt.x || origin.x > b.maxPt.x) continue;
            }
            else
            {
                float inv = 1.0f / dir.x;
                float t1 = (b.minPt.x - origin.x) * inv;
                float t2 = (b.maxPt.x - origin.x) * inv;
                XMFLOAT3 n1 = { -1.0f, 0.0f, 0.0f };
                if (t1 > t2) { std::swap(t1, t2); n1.x = 1.0f; }
                if (t1 > tmin) { tmin = t1; nMin = n1; }
                tmax = std::min(tmax, t2);
                if (tmin > tmax) continue;
            }
            // Y slab (buildings span 0..b.maxPt.y)
            if (std::fabs(dir.y) < 1e-6f)
            {
                if (origin.y < 0.0f || origin.y > b.maxPt.y) continue;
            }
            else
            {
                float inv = 1.0f / dir.y;
                float t1 = (0.0f - origin.y) * inv;
                float t2 = (b.maxPt.y - origin.y) * inv;
                XMFLOAT3 n1 = { 0.0f, -1.0f, 0.0f };
                if (t1 > t2) { std::swap(t1, t2); n1.y = 1.0f; }
                if (t1 > tmin) { tmin = t1; nMin = n1; }
                tmax = std::min(tmax, t2);
                if (tmin > tmax) continue;
            }
            // Z slab
            if (std::fabs(dir.z) < 1e-6f)
            {
                if (origin.z < b.minPt.z || origin.z > b.maxPt.z) continue;
            }
            else
            {
                float inv = 1.0f / dir.z;
                float t1 = (b.minPt.z - origin.z) * inv;
                float t2 = (b.maxPt.z - origin.z) * inv;
                XMFLOAT3 n1 = { 0.0f, 0.0f, -1.0f };
                if (t1 > t2) { std::swap(t1, t2); n1.z = 1.0f; }
                if (t1 > tmin) { tmin = t1; nMin = n1; }
                tmax = std::min(tmax, t2);
                if (tmin > tmax) continue;
            }

            if (tmin > 0.01f && tmin < bestT)
            {
                bestT = tmin;
                bestN = nMin;
                hit = true;
            }
        }

        if (hit)
        {
            outT = bestT;
            outHitPos = { origin.x + dir.x * bestT, origin.y + dir.y * bestT, origin.z + dir.z * bestT };
            outNormal = bestN;
        }
        return hit;
    }

    bool RaycastSphere(const XMFLOAT3& origin, const XMFLOAT3& dir, float maxDist, const XMFLOAT3& center, float radius, float& outT)
    {
        float ox = origin.x - center.x;
        float oy = origin.y - center.y;
        float oz = origin.z - center.z;
        float b = ox * dir.x + oy * dir.y + oz * dir.z;
        float c = ox * ox + oy * oy + oz * oz - radius * radius;
        if (c > 0.0f && b > 0.0f) return false;
        float disc = b * b - c;
        if (disc < 0.0f) return false;
        float t = -b - std::sqrt(disc);
        if (t < 0.0f) t = 0.0f;
        if (t > maxDist) return false;
        outT = t;
        return true;
    }

    XMFLOAT3 ClampCameraAgainstAABBs(const XMFLOAT3& target, const XMFLOAT3& desiredCam, const std::vector<AABB>& colliders)
    {
        XMFLOAT3 dir = { desiredCam.x - target.x, desiredCam.y - target.y, desiredCam.z - target.z };
        float totalLen = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
        if (totalLen < 0.05f) return { desiredCam.x, std::max(0.95f, desiredCam.y), desiredCam.z };

        // v3.3.0: Safe minimum pull-in distance (1.55 m) with smooth vertical & shoulder lift
        // when pinched against a wall so the camera NEVER clips inside the player's head/torso.
        const float minSafeDist = std::min(totalLen, 1.55f);
        const float minT = std::clamp(minSafeDist / totalLen, 0.28f, 1.0f);
        float bestT = 1.0f;
        bool hitWall = false;
        const int steps = 20;
        for (int s = 1; s <= steps; ++s)
        {
            float t = static_cast<float>(s) / static_cast<float>(steps);
            XMFLOAT3 p = { target.x + dir.x * t, target.y + dir.y * t, target.z + dir.z * t };
            for (const auto& b : colliders)
            {
                if (p.y > b.maxPt.y + 0.35f) continue;
                if (p.x > b.minPt.x - 0.35f && p.x < b.maxPt.x + 0.35f &&
                    p.z > b.minPt.z - 0.35f && p.z < b.maxPt.z + 0.35f)
                {
                    bestT = std::max(minT, t - 0.07f);
                    hitWall = true;
                    break;
                }
            }
            if (hitWall) break;
        }
        XMFLOAT3 out = {
            target.x + dir.x * bestT,
            std::max(0.95f, target.y + dir.y * bestT),
            target.z + dir.z * bestT
        };
        if (hitWall && bestT * totalLen < 2.2f)
        {
            float pinch = 1.0f - std::clamp((bestT * totalLen - minSafeDist) / std::max(0.1f, 2.2f - minSafeDist), 0.0f, 1.0f);
            // Smooth over-the-shoulder & vertical clearance when backed tight into a corner
            float horizLen = std::sqrt(dir.x * dir.x + dir.z * dir.z);
            if (horizLen > 0.05f)
            {
                float rx = -dir.z / horizLen;
                float rz =  dir.x / horizLen;
                out.x += rx * (0.42f * pinch);
                out.z += rz * (0.42f * pinch);
            }
            out.y += 0.38f * pinch;
        }
        return out;
    }

    float Dist2D(const XMFLOAT3& a, const XMFLOAT3& b)
    {
        float dx = a.x - b.x;
        float dz = a.z - b.z;
        return std::sqrt(dx * dx + dz * dz);
    }

    bool IsInForwardBox(const XMFLOAT3& origin, float yaw, float length, float halfWidth, const XMFLOAT3& pt, float ptRadius)
    {
        float fx = std::sin(yaw);
        float fz = std::cos(yaw);
        float rx = fz;
        float rz = -fx;
        float dx = pt.x - origin.x;
        float dz = pt.z - origin.z;
        float fwd = dx * fx + dz * fz;
        float side = std::fabs(dx * rx + dz * rz);
        return (fwd > -ptRadius && fwd < length + ptRadius && side < halfWidth + ptRadius);
    }

    // =========================================================================
    // v3.4.0: Zero-Tangling Spatial Hash Grid + Capsule/OBB/Multi-Sphere +
    //         Baumgarte Impulse Solver + ORCA Velocity Avoidance + Safe Sweeps
    // =========================================================================
    SpatialHashGrid::SpatialHashGrid()
    {
        m_buckets.resize(kBucketCount);
        m_dedupStamp.reserve(1024);
    }

    void SpatialHashGrid::Clear()
    {
        ++m_stamp;
        if (m_stamp == 0)
        {
            for (auto& b : m_buckets) { b.stamp = 0; b.ids.clear(); }
            m_stamp = 1;
        }
    }

    void SpatialHashGrid::InsertPoint(int id, float x, float z, float radius)
    {
        int x0 = CellCoord(x - radius), x1 = CellCoord(x + radius);
        int z0 = CellCoord(z - radius), z1 = CellCoord(z + radius);
        for (int cz = z0; cz <= z1; ++cz)
        {
            for (int cx = x0; cx <= x1; ++cx)
            {
                auto& b = m_buckets[HashCell(cx, cz)];
                if (b.stamp != m_stamp) { b.stamp = m_stamp; b.ids.clear(); }
                b.ids.push_back(id);
            }
        }
    }

    void SpatialHashGrid::InsertAABB(int id, const AABB& box)
    {
        int x0 = CellCoord(box.minPt.x), x1 = CellCoord(box.maxPt.x);
        int z0 = CellCoord(box.minPt.z), z1 = CellCoord(box.maxPt.z);
        for (int cz = z0; cz <= z1; ++cz)
        {
            for (int cx = x0; cx <= x1; ++cx)
            {
                auto& b = m_buckets[HashCell(cx, cz)];
                if (b.stamp != m_stamp) { b.stamp = m_stamp; b.ids.clear(); }
                b.ids.push_back(id);
            }
        }
    }

    void SpatialHashGrid::QueryRadius(float x, float z, float radius, std::vector<int>& outIds) const
    {
        outIds.clear();
        ++m_queryStamp;
        if (m_queryStamp == 0)
        {
            std::fill(m_dedupStamp.begin(), m_dedupStamp.end(), 0u);
            m_queryStamp = 1;
        }
        int x0 = CellCoord(x - radius), x1 = CellCoord(x + radius);
        int z0 = CellCoord(z - radius), z1 = CellCoord(z + radius);
        for (int cz = z0; cz <= z1; ++cz)
        {
            for (int cx = x0; cx <= x1; ++cx)
            {
                const auto& b = m_buckets[HashCell(cx, cz)];
                if (b.stamp != m_stamp) continue;
                for (int id : b.ids)
                {
                    if (id < 0) continue;
                    if (static_cast<size_t>(id) >= m_dedupStamp.size())
                        m_dedupStamp.resize(static_cast<size_t>(id) + 64, 0u);
                    if (m_dedupStamp[static_cast<size_t>(id)] != m_queryStamp)
                    {
                        m_dedupStamp[static_cast<size_t>(id)] = m_queryStamp;
                        outIds.push_back(id);
                    }
                }
            }
        }
    }

    void SpatialHashGrid::QueryAABB(const AABB& box, std::vector<int>& outIds) const
    {
        outIds.clear();
        ++m_queryStamp;
        if (m_queryStamp == 0)
        {
            std::fill(m_dedupStamp.begin(), m_dedupStamp.end(), 0u);
            m_queryStamp = 1;
        }
        int x0 = CellCoord(box.minPt.x), x1 = CellCoord(box.maxPt.x);
        int z0 = CellCoord(box.minPt.z), z1 = CellCoord(box.maxPt.z);
        for (int cz = z0; cz <= z1; ++cz)
        {
            for (int cx = x0; cx <= x1; ++cx)
            {
                const auto& b = m_buckets[HashCell(cx, cz)];
                if (b.stamp != m_stamp) continue;
                for (int id : b.ids)
                {
                    if (id < 0) continue;
                    if (static_cast<size_t>(id) >= m_dedupStamp.size())
                        m_dedupStamp.resize(static_cast<size_t>(id) + 64, 0u);
                    if (m_dedupStamp[static_cast<size_t>(id)] != m_queryStamp)
                    {
                        m_dedupStamp[static_cast<size_t>(id)] = m_queryStamp;
                        outIds.push_back(id);
                    }
                }
            }
        }
    }

    bool ResolveCircleVsAABBsGrid(XMFLOAT3& pos, float radius, const std::vector<AABB>& colliders, const SpatialHashGrid* grid, XMFLOAT3* outNormal)
    {
        if (!grid)
        {
            XMFLOAT3 n = { 0, 0, 0 };
            bool h = ResolveCircleVsAABBsNormal(pos, radius, colliders, n);
            if (outNormal) *outNormal = n;
            return h;
        }
        static thread_local std::vector<int> cand;
        grid->QueryRadius(pos.x, pos.z, radius + 1.0f, cand);
        bool hit = false;
        XMFLOAT3 accN = { 0, 0, 0 };
        constexpr float kSlop = 0.015f;
        for (int iter = 0; iter < 2; ++iter)
        {
            for (int idx : cand)
            {
                if (idx < 0 || idx >= static_cast<int>(colliders.size())) continue;
                const auto& b = colliders[static_cast<size_t>(idx)];
                if (pos.y >= b.maxPt.y - 0.35f) continue;
                if (pos.y + 1.85f < b.minPt.y) continue;
                float cx = std::clamp(pos.x, b.minPt.x, b.maxPt.x);
                float cz = std::clamp(pos.z, b.minPt.z, b.maxPt.z);
                float dx = pos.x - cx;
                float dz = pos.z - cz;
                float distSq = dx * dx + dz * dz;
                if (distSq < radius * radius)
                {
                    if (distSq > 1e-6f)
                    {
                        float dist = std::sqrt(distSq);
                        float pen = radius - dist;
                        if (pen > kSlop)
                        {
                            float nx = dx / dist, nz = dz / dist;
                            float push = (pen - kSlop) * 0.85f + kSlop;
                            pos.x += nx * push;
                            pos.z += nz * push;
                            accN.x += nx; accN.z += nz;
                            hit = true;
                        }
                    }
                    else
                    {
                        float dL = std::fabs(pos.x - b.minPt.x);
                        float dR = std::fabs(b.maxPt.x - pos.x);
                        float dB = std::fabs(pos.z - b.minPt.z);
                        float dF = std::fabs(b.maxPt.z - pos.z);
                        float m = std::min(std::min(dL, dR), std::min(dB, dF));
                        if (m == dL) { pos.x = b.minPt.x - radius; accN.x -= 1.0f; }
                        else if (m == dR) { pos.x = b.maxPt.x + radius; accN.x += 1.0f; }
                        else if (m == dB) { pos.z = b.minPt.z - radius; accN.z -= 1.0f; }
                        else { pos.z = b.maxPt.z + radius; accN.z += 1.0f; }
                        hit = true;
                    }
                }
            }
        }
        if (outNormal)
        {
            float nl = std::sqrt(accN.x * accN.x + accN.z * accN.z);
            if (nl > 1e-4f) *outNormal = { accN.x / nl, 0.0f, accN.z / nl };
            else *outNormal = { 0, 0, 0 };
        }
        return hit;
    }

    void SolveImpulseSeparation(
        XMFLOAT3& posA, float& velAX, float& velAZ, float invMassA,
        XMFLOAT3& posB, float& velBX, float& velBZ, float invMassB,
        const XMFLOAT2& normal, float pen, float restitution)
    {
        float invSum = invMassA + invMassB;
        if (invSum <= 1e-6f) return;
        constexpr float kSlop = 0.015f;     // 1.5 cm Baumgarte slop eliminates jitter/spasm
        constexpr float kBaumgarte = 0.42f; // smooth positional stabilization per iteration
        float corr = std::max(0.0f, pen - kSlop) * kBaumgarte / invSum;
        posA.x += normal.x * corr * invMassA;
        posA.z += normal.y * corr * invMassA;
        posB.x -= normal.x * corr * invMassB;
        posB.z -= normal.y * corr * invMassB;

        float rvx = velAX - velBX;
        float rvz = velAZ - velBZ;
        float vn = rvx * normal.x + rvz * normal.y;
        if (vn < 0.0f)
        {
            float j = -(1.0f + restitution) * vn / invSum;
            velAX += normal.x * j * invMassA;
            velAZ += normal.y * j * invMassA;
            velBX -= normal.x * j * invMassB;
            velBZ -= normal.y * j * invMassB;
        }
    }

    bool ResolveCapsuleVsCapsule(
        Capsule2D& a, float& velAX, float& velAZ, float invMassA,
        Capsule2D& b, float& velBX, float& velBZ, float invMassB,
        float restitution)
    {
        // Vertical overlap check (players on roofs/bridges never collide with street entities!)
        if (a.base.y > b.base.y + b.height || b.base.y > a.base.y + a.height) return false;
        float minDist = a.radius + b.radius;
        bool collided = false;
        for (int iter = 0; iter < 2; ++iter)
        {
            float dx = a.base.x - b.base.x;
            float dz = a.base.z - b.base.z;
            float dSq = dx * dx + dz * dz;
            if (dSq >= minDist * minDist) break;
            float d = std::sqrt(std::max(dSq, 1e-6f));
            XMFLOAT2 n = (d > 1e-4f) ? XMFLOAT2{ dx / d, dz / d } : XMFLOAT2{ 1.0f, 0.0f };
            float pen = minDist - d;
            SolveImpulseSeparation(a.base, velAX, velAZ, invMassA, b.base, velBX, velBZ, invMassB, n, pen, restitution);
            collided = true;
        }
        return collided;
    }

    bool ResolveOBBVsOBB(
        const XMFLOAT3& cA, float yawA, float halfWA, float halfLA,
        const XMFLOAT3& cB, float yawB, float halfWB, float halfLB,
        XMFLOAT2& outNormal, float& outPen)
    {
        if (std::fabs(cA.y - cB.y) > 2.8f) return false;
        float sA = std::sin(yawA), coA = std::cos(yawA);
        float sB = std::sin(yawB), coB = std::cos(yawB);
        XMFLOAT2 axes[4] = {
            { coA, -sA }, { sA, coA }, // A right, A forward
            { coB, -sB }, { sB, coB }  // B right, B forward
        };
        float dx = cA.x - cB.x;
        float dz = cA.z - cB.z;
        float minPen = 1e9f;
        XMFLOAT2 bestAxis = { 1.0f, 0.0f };
        for (int i = 0; i < 4; ++i)
        {
            const XMFLOAT2& ax = axes[i];
            float projA = halfWA * std::fabs(axes[0].x * ax.x + axes[0].y * ax.y)
                        + halfLA * std::fabs(axes[1].x * ax.x + axes[1].y * ax.y);
            float projB = halfWB * std::fabs(axes[2].x * ax.x + axes[2].y * ax.y)
                        + halfLB * std::fabs(axes[3].x * ax.x + axes[3].y * ax.y);
            float dist = std::fabs(dx * ax.x + dz * ax.y);
            float pen = (projA + projB) - dist;
            if (pen <= 0.0f) return false;
            if (pen < minPen)
            {
                minPen = pen;
                float sign = ((dx * ax.x + dz * ax.y) >= 0.0f) ? 1.0f : -1.0f;
                bestAxis = { ax.x * sign, ax.y * sign };
            }
        }
        outNormal = bestAxis;
        outPen = minPen;
        return true;
    }

    DinoSphereChain BuildDinoSphereChain(const XMFLOAT3& pos, float yaw, float scale, bool isFlyer, float animPhase)
    {
        DinoSphereChain chain;
        float fx = std::sin(yaw), fz = std::cos(yaw);
        float rx = fz, rz = -fx;
        float sway = std::sin(animPhase * 2.6f) * 0.28f * scale;
        // Sphere 0: Torso core
        chain.pts[0] = { pos.x, pos.y + 0.9f * scale, pos.z };
        chain.rads[0] = std::clamp(0.85f * scale, 0.55f, 2.8f);
        // Sphere 1: Head / neck forward
        chain.pts[1] = { pos.x + fx * (1.35f * scale) + rx * (sway * 0.35f), pos.y + 1.25f * scale, pos.z + fz * (1.35f * scale) + rz * (sway * 0.35f) };
        chain.rads[1] = std::clamp(0.62f * scale, 0.42f, 2.1f);
        // Sphere 2: Tail aft (swaying slightly with stride)
        chain.pts[2] = { pos.x - fx * (1.55f * scale) - rx * sway, pos.y + 0.85f * scale, pos.z - fz * (1.55f * scale) - rz * sway };
        chain.rads[2] = std::clamp(0.58f * scale, 0.38f, 1.9f);
        chain.count = 3;
        if (isFlyer)
        {
            float wingSpan = std::clamp(1.65f * scale, 1.1f, 3.8f);
            float flapY = std::sin(animPhase * 5.2f) * 0.45f * scale;
            chain.pts[3] = { pos.x + rx * wingSpan, pos.y + 0.95f * scale + flapY, pos.z + rz * wingSpan };
            chain.rads[3] = std::clamp(0.52f * scale, 0.35f, 1.4f);
            chain.pts[4] = { pos.x - rx * wingSpan, pos.y + 0.95f * scale + flapY, pos.z - rz * wingSpan };
            chain.rads[4] = std::clamp(0.52f * scale, 0.35f, 1.4f);
            chain.count = 5;
        }
        return chain;
    }

    bool ResolveDinoChainVsAABBs(XMFLOAT3& pos, float yaw, float scale, bool isFlyer, float animPhase, const std::vector<AABB>& colliders, const SpatialHashGrid* grid)
    {
        DinoSphereChain chain = BuildDinoSphereChain(pos, yaw, scale, isFlyer, animPhase);
        bool anyHit = false;
        for (int i = 0; i < chain.count; ++i)
        {
            XMFLOAT3 p = chain.pts[i];
            XMFLOAT3 orig = p;
            if (ResolveCircleVsAABBsGrid(p, chain.rads[i], colliders, grid))
            {
                float dx = p.x - orig.x;
                float dz = p.z - orig.z;
                // Torso gets full correction; extremities share smoothed push so tails/wings never clip walls or jitter!
                float w = (i == 0) ? 1.0f : 0.65f;
                pos.x += dx * w;
                pos.z += dz * w;
                anyHit = true;
            }
        }
        return anyHit;
    }

    bool ResolveDinoChainVsOBB(XMFLOAT3& pos, float yaw, float scale, bool isFlyer, float animPhase, const XMFLOAT3& obbCenter, float obbYaw, float halfW, float halfL, XMFLOAT2* outNormal, float* outPen)
    {
        DinoSphereChain chain = BuildDinoSphereChain(pos, yaw, scale, isFlyer, animPhase);
        bool anyHit = false;
        float maxPen = 0.0f;
        XMFLOAT2 bestN = { 0, 0 };
        for (int i = 0; i < chain.count; ++i)
        {
            if (std::fabs(chain.pts[i].y - obbCenter.y) > 3.2f) continue;
            XMFLOAT3 p = chain.pts[i];
            XMFLOAT3 orig = p;
            XMFLOAT2 n = { 0, 0 };
            float pen = 0.0f;
            if (ResolveCircleVsOBB(p, chain.rads[i], obbCenter, obbYaw, halfW, halfL, &n, &pen))
            {
                float w = (i == 0) ? 0.90f : 0.55f;
                pos.x += (p.x - orig.x) * w;
                pos.z += (p.z - orig.z) * w;
                if (pen > maxPen) { maxPen = pen; bestN = n; }
                anyHit = true;
            }
        }
        if (outNormal) *outNormal = bestN;
        if (outPen) *outPen = maxPen;
        return anyHit;
    }

    XMFLOAT2 ComputeOrcaVelocity(const OrcaAgent& self, const std::vector<OrcaAgent>& neighbors, XMFLOAT2 prefVel, float maxSpeed, float timeHorizon)
    {
        XMFLOAT2 vel = prefVel;
        float invTau = 1.0f / std::max(timeHorizon, 0.25f);
        for (const auto& nb : neighbors)
        {
            float relPx = nb.pos.x - self.pos.x;
            float relPz = nb.pos.y - self.pos.y;
            float distSq = relPx * relPx + relPz * relPz;
            float combinedR = self.radius + nb.radius + 0.18f;
            float maxCheckR = combinedR + maxSpeed * timeHorizon + 2.5f;
            if (distSq > maxCheckR * maxCheckR || distSq < 1e-6f) continue;

            float relVx = vel.x - nb.vel.x;
            float relVz = vel.y - nb.vel.y;
            float combinedRSq = combinedR * combinedR;
            XMFLOAT2 u = { 0.0f, 0.0f };
            XMFLOAT2 n = { 0.0f, 0.0f };

            if (distSq > combinedRSq)
            {
                // Time-horizon velocity obstacle projection
                float wx = relVx - relPx * invTau;
                float wz = relVz - relPz * invTau;
                float wLenSq = wx * wx + wz * wz;
                float dotProd = wx * relPx + wz * relPz;
                if (dotProd < 0.0f && dotProd * dotProd > combinedRSq * wLenSq)
                {
                    float wLen = std::sqrt(std::max(wLenSq, 1e-6f));
                    n = { wx / wLen, wz / wLen };
                    float push = combinedR * invTau - wLen;
                    if (push > 0.0f) u = { n.x * push, n.y * push };
                }
                else
                {
                    // Project onto closest velocity-obstacle leg
                    float dist = std::sqrt(distSq);
                    float leg = std::sqrt(std::max(distSq - combinedRSq, 1e-4f));
                    float cross = relPx * wz - relPz * wx;
                    if (cross > 0.0f)
                        n = { (relPx * leg - relPz * combinedR) / distSq, (relPx * combinedR + relPz * leg) / distSq };
                    else
                        n = { -(relPx * leg + relPz * combinedR) / distSq, -(-relPx * combinedR + relPz * leg) / distSq };
                    // Only apply if current relative velocity enters VO
                    float proj = relVx * (-n.y) + relVz * n.x;
                    float pen = (relVx * n.x + relVz * n.y);
                    if (pen < 0.0f && proj > 0.0f)
                        u = { -n.x * pen * 0.65f, -n.y * pen * 0.65f };
                }
            }
            else
            {
                // Already overlapping: smooth separation velocity
                float dist = std::sqrt(distSq);
                n = { -relPx / dist, -relPz / dist };
                float push = (combinedR - dist) * 3.2f;
                u = { n.x * push, n.y * push };
            }

            float share = (nb.weight > 5.0f) ? 1.0f : 0.52f;
            vel.x += u.x * share;
            vel.y += u.y * share;
        }
        float spdSq = vel.x * vel.x + vel.y * vel.y;
        if (spdSq > maxSpeed * maxSpeed && spdSq > 1e-6f)
        {
            float invS = maxSpeed / std::sqrt(spdSq);
            vel.x *= invS;
            vel.y *= invS;
        }
        return vel;
    }

    XMFLOAT3 FindSafeClearanceSpot(
        const XMFLOAT3& anchor, float yaw, float entityRadius,
        const std::vector<AABB>& colliders, const SpatialHashGrid* bldGrid,
        const std::vector<XMFLOAT3>& obstacleCenters, const std::vector<float>& obstacleRadii)
    {
        // 8-slot spiral sweep (left, right, back-left, back-right, front-left, front-right, back, front)
        static const float kAngles[8] = { -1.5708f, 1.5708f, -2.3562f, 2.3562f, -0.7854f, 0.7854f, 3.1416f, 0.0f };
        static const float kRings[3]  = { 1.85f, 3.15f, 4.55f };
        auto isClear = [&](const XMFLOAT3& cand) -> bool {
            XMFLOAT3 test = cand;
            if (ResolveCircleVsAABBsGrid(test, entityRadius + 0.15f, colliders, bldGrid))
            {
                float ddx = test.x - cand.x, ddz = test.z - cand.z;
                if (ddx * ddx + ddz * ddz > 0.04f) return false;
            }
            size_t nObs = std::min(obstacleCenters.size(), obstacleRadii.size());
            for (size_t i = 0; i < nObs; ++i)
            {
                if (std::fabs(obstacleCenters[i].y - cand.y) > 2.6f) continue;
                float dx = cand.x - obstacleCenters[i].x;
                float dz = cand.z - obstacleCenters[i].z;
                float minR = entityRadius + obstacleRadii[i];
                if (dx * dx + dz * dz < minR * minR) return false;
            }
            return true;
        };

        for (float r : kRings)
        {
            for (float aOff : kAngles)
            {
                float ang = yaw + aOff;
                XMFLOAT3 cand = {
                    anchor.x + std::sin(ang) * r,
                    anchor.y,
                    anchor.z + std::cos(ang) * r
                };
                float gY = GetSurfaceHeight(cand.x, cand.z, anchor.y);
                float roofY = GetRoofSupportY(cand, entityRadius, anchor.y, colliders);
                cand.y = (anchor.y > gY + 1.8f && roofY > gY + 1.0f) ? roofY : gY;
                if (isClear(cand)) return cand;
            }
        }
        XMFLOAT3 fallback = { anchor.x - std::cos(yaw) * 2.2f, GetSurfaceHeight(anchor.x, anchor.z, anchor.y), anchor.z + std::sin(yaw) * 2.2f };
        ResolveCircleVsAABBsGrid(fallback, entityRadius, colliders, bldGrid);
        return fallback;
    }


    // =========================================================================
    // v4.0.0: Articulated Knockdown Ragdoll / Spring-Collapse Solver
    // =========================================================================
    void InitKnockdownRagdoll(RagdollState& rd, float impulseX, float impulseZ, float upwardVel)
    {
        float spd = std::sqrt(impulseX * impulseX + impulseZ * impulseZ);
        if (!std::isfinite(spd)) spd = 4.0f;
        rd.active = true;
        rd.settled = false;
        rd.pelvisY = 0.88f;
        rd.torsoPitch = 0.25f;
        rd.torsoRoll = std::clamp((impulseX - impulseZ) * 0.04f, -0.35f, 0.35f);
        rd.pitchVel = std::clamp(3.6f + spd * 0.35f + upwardVel * 0.25f, 3.0f, 11.5f);
        rd.rollVel = std::clamp((impulseX * 0.22f - impulseZ * 0.18f), -5.5f, 5.5f);
        rd.armLAngle = -0.85f;
        rd.armRAngle =  0.95f;
        rd.legLAngle =  0.42f;
        rd.legRAngle = -0.38f;
        rd.bounceCount = 0.0f;
    }

    void StepKnockdownRagdoll(
        RagdollState& rd,
        XMFLOAT3& pos,
        float& velX,
        float& velY,
        float& velZ,
        float groundY,
        float dt,
        const std::vector<AABB>& colliders,
        const SpatialHashGrid* bldGrid)
    {
        if (!std::isfinite(dt) || dt <= 0.0f) return;
        float stepDt = std::min(dt, 0.05f);
        if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z))
        {
            pos = { 0.0f, groundY, 0.0f };
            velX = velY = velZ = 0.0f;
            rd.settled = true;
            return;
        }
        if (!std::isfinite(velX)) velX = 0.0f;
        if (!std::isfinite(velY)) velY = 0.0f;
        if (!std::isfinite(velZ)) velZ = 0.0f;

        // Horizontal integration + ground-contact friction
        pos.x += velX * stepDt;
        pos.z += velZ * stepDt;
        bool onGround = (pos.y <= groundY + 0.06f);
        float linDamp = std::max(0.0f, 1.0f - (onGround ? 5.8f : 1.15f) * stepDt);
        velX *= linDamp;
        velZ *= linDamp;

        // Vertical gravity + damped multi-body bounce onto exact ground height
        velY -= 17.5f * stepDt;
        pos.y += velY * stepDt;
        if (pos.y <= groundY)
        {
            pos.y = groundY;
            if (velY < -2.4f && rd.bounceCount < 2.0f)
            {
                velY = -velY * 0.24f;
                rd.bounceCount += 1.0f;
                rd.pitchVel *= 0.55f;
                rd.rollVel  *= 0.50f;
            }
            else
            {
                velY = 0.0f;
            }
        }

        // Building clearance via spatial grid (zero wall clipping!)
        ResolveCircleVsAABBsGrid(pos, 0.52f, colliders, bldGrid);

        // Articulated spring-collapse of torso pitch/roll & limbs toward resting supine pose
        const float targetPitch = 1.52f;
        float pitchErr = targetPitch - rd.torsoPitch;
        rd.pitchVel += (pitchErr * 28.0f - rd.pitchVel * 7.2f) * stepDt;
        rd.torsoPitch = std::clamp(rd.torsoPitch + rd.pitchVel * stepDt, 0.0f, 1.62f);

        float rollTarget = std::clamp(rd.torsoRoll, -0.45f, 0.45f) * (onGround ? 0.65f : 1.0f);
        rd.rollVel += ((rollTarget - rd.torsoRoll) * 18.0f - rd.rollVel * 6.5f) * stepDt;
        rd.torsoRoll = std::clamp(rd.torsoRoll + rd.rollVel * stepDt, -0.75f, 0.75f);

        float targetPelvis = onGround ? 0.19f : 0.55f;
        rd.pelvisY += (targetPelvis - rd.pelvisY) * std::min(1.0f, 9.0f * stepDt);

        // Limbs splay naturally during tumble and relax onto the pavement
        float hSpd = std::sqrt(velX * velX + velZ * velZ);
        float splay = std::clamp(hSpd * 0.12f, 0.0f, 0.75f);
        rd.armLAngle += ((-0.95f - splay * 0.45f) - rd.armLAngle) * std::min(1.0f, 7.0f * stepDt);
        rd.armRAngle += (( 1.05f + splay * 0.45f) - rd.armRAngle) * std::min(1.0f, 7.0f * stepDt);
        rd.legLAngle += (( 0.28f + splay * 0.25f) - rd.legLAngle) * std::min(1.0f, 7.0f * stepDt);
        rd.legRAngle += ((-0.22f - splay * 0.25f) - rd.legRAngle) * std::min(1.0f, 7.0f * stepDt);

        if (onGround && hSpd < 0.25f && std::fabs(rd.pitchVel) < 0.25f)
            rd.settled = true;
    }

    // =========================================================================
    // v4.0.0: Aerodynamic Pteranodon / Quetzalcoatlus Flight & Downtown Thermals
    // =========================================================================
    float ComputeDowntownThermalUpdraft(float x, float z, float altitude)
    {
        if (altitude < 4.0f || altitude > 260.0f) return 0.0f;
        struct ThermalCol { float tx, tz, rad, strength; };
        static const ThermalCol kThermals[4] = {
            { -412.5f, -457.5f, 78.0f, 4.8f }, // Devon Energy Center (main skyline updraft)
            { -217.5f, -375.0f, 58.0f, 3.6f }, // BOK Park Plaza
            {  -30.0f, -570.0f, 58.0f, 3.4f }, // BancFirst Tower
            { -457.5f, -232.5f, 52.0f, 3.0f }  // Myriad Gardens Crystal Bridge warm pocket
        };
        float bestLift = 0.0f;
        for (const auto& tc : kThermals)
        {
            float dx = x - tc.tx, dz = z - tc.tz;
            float d2 = dx * dx + dz * dz;
            float r2 = tc.rad * tc.rad;
            if (d2 < r2)
            {
                float radial = 1.0f - (d2 / r2);
                float altEnv = std::clamp((altitude - 4.0f) / 16.0f, 0.0f, 1.0f) *
                               std::clamp((260.0f - altitude) / 45.0f, 0.0f, 1.0f);
                bestLift = std::max(bestLift, tc.strength * radial * radial * altEnv);
            }
        }
        return bestLift;
    }

    AerodynamicFlightOutput ComputeAerodynamicFlight(const AerodynamicFlightInput& in, float dt)
    {
        AerodynamicFlightOutput out;
        float stepDt = std::clamp(dt, 0.001f, 0.05f);
        float airspeed = std::sqrt(in.velX * in.velX + in.velZ * in.velZ);
        float agl = std::max(0.0f, in.pos.y - in.groundY);

        out.velY = in.velY;
        out.pitch = in.pitch;
        out.roll = in.roll;

        // Downtown thermal updraft around Devon Tower & skyline
        out.thermalLift = ComputeDowntownThermalUpdraft(in.pos.x, in.pos.z, agl);
        out.inThermal = (out.thermalLift > 0.65f) && in.isFlying;

        // Aerodynamic lift & quadratic drag model
        const float kStallSpeed = 6.5f;
        const float kCruiseSpeed = 16.5f;
        float normSpd = std::clamp(airspeed / kCruiseSpeed, 0.0f, 1.8f);
        float aeroLift = 5.4f * normSpd * std::cos(in.roll * 0.85f); // banking slightly trades lift for turn rate
        float aeroDragSink = 0.65f + 0.35f * normSpd * normSpd;

        if (in.holdFlap)
        {
            out.velY = std::min(in.maxClimbSpeed, out.velY + (26.0f + out.thermalLift * 0.8f) * stepDt);
            out.pitch = std::clamp(out.pitch - 1.55f * stepDt, -0.38f, 0.42f);
            out.speedMul = 1.04f;
        }
        else if (in.holdDive)
        {
            out.velY = std::max(-in.maxClimbSpeed * 1.35f, out.velY - 30.0f * stepDt);
            out.pitch = std::clamp(out.pitch + 1.85f * stepDt, -0.38f, 0.46f);
            out.speedMul = 1.28f; // Diving converts altitude into airspeed!
        }
        else if (in.isFlying)
        {
            // Stall envelope: below stallSpeed without flapping, nose drops gently & gains airspeed
            if (airspeed < kStallSpeed && agl > 4.5f)
            {
                out.stalling = true;
                float stallSink = -3.8f + out.thermalLift;
                out.velY += (stallSink - out.velY) * std::min(1.0f, 3.2f * stepDt);
                out.pitch += (0.24f - out.pitch) * std::min(1.0f, 3.5f * stepDt);
                out.speedMul = 1.08f;
            }
            else
            {
                float netVert = (aeroLift - 5.1f) - aeroDragSink * (in.sprinting ? 0.35f : 0.75f) + out.thermalLift;
                float targetVy = std::clamp(netVert, -4.5f, in.maxClimbSpeed * 0.65f);
                out.velY += (targetVy - out.velY) * std::min(1.0f, 3.8f * stepDt);
                float targetPitch = std::clamp(-out.velY * 0.032f, -0.26f, 0.28f);
                out.pitch += (targetPitch - out.pitch) * std::min(1.0f, 4.2f * stepDt);
                out.speedMul = 1.0f + std::clamp(out.thermalLift * 0.03f, 0.0f, 0.14f);
            }
        }

        // Automatic landing talon flare when approaching flat rooftops or streets at low speed
        if (in.isFlying && !in.holdFlap && agl < 3.6f && agl > 0.18f && airspeed < 12.5f && out.velY <= 0.4f)
        {
            out.landingFlare = true;
            float flareTargetVy = std::max(-1.65f, -agl * 0.75f);
            out.velY += (flareTargetVy - out.velY) * std::min(1.0f, 7.5f * stepDt);
            out.pitch += (-0.18f - out.pitch) * std::min(1.0f, 6.5f * stepDt); // Nose-up talon flare!
            out.speedMul *= 0.84f;
        }

        // Coordinated banking roll proportional to steering & airspeed
        float bankGain = in.isFlying ? (0.46f + 0.18f * std::clamp(normSpd, 0.0f, 1.0f)) : 0.36f;
        float targetRoll = std::clamp(-in.steerX * bankGain, -0.62f, 0.62f);
        if (std::fabs(in.steerX) < 0.04f) targetRoll = 0.0f;
        out.roll += (targetRoll - out.roll) * std::min(1.0f, 5.8f * stepDt);

        if (in.pos.y + out.velY * stepDt <= in.groundY + 0.18f && !in.holdFlap && out.velY <= 1.2f)
            out.touchdown = true;

        return out;
    }

}
