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
                // Solid rooftop surface if entity is at or above roof level (with generous landing tolerance)
                if (currentY >= b.maxPt.y - 1.15f)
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
}
