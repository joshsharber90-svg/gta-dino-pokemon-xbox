#pragma once
#include <cmath>
#include "d3d_types.h"
#include <vector>

namespace physics
{
    bool ResolveCircleVsAABBs(XMFLOAT3& pos, float radius, const std::vector<AABB>& colliders);
    bool ResolveCircleVsAABBsNormal(XMFLOAT3& pos, float radius, const std::vector<AABB>& colliders, XMFLOAT3& outNormal);
    bool ResolveSweptCircleVsAABBs(const XMFLOAT3& oldPos, XMFLOAT3& newPos, float radius, const std::vector<AABB>& colliders, XMFLOAT3* outNormal = nullptr);
    float GetRoofSupportY(const XMFLOAT3& pos, float radius, float currentY, const std::vector<AABB>& colliders);

    // Tight Oriented Bounding Box (2D XZ) collision for cars (matches actual fender/door dimensions)
    bool ResolveCircleVsOBB(XMFLOAT3& pos, float radius, const XMFLOAT3& obbCenter, float obbYaw, float halfW, float halfL, XMFLOAT2* outNormal = nullptr, float* outPen = nullptr);
    // Solid circle-vs-circle separation (people, dinos, multi-capsule segments)
    bool ResolveCircleVsCircle(XMFLOAT3& posA, float radA, XMFLOAT3& posB, float radB, float weightA, float weightB, XMFLOAT2* outNormal = nullptr);

    // 3D Raycast against building AABBs & spheres (for true reticle aiming & solid projectile-vs-building impact!)
    bool RaycastAABBs(const XMFLOAT3& origin, const XMFLOAT3& dir, float maxDist, const std::vector<AABB>& colliders, float& outT, XMFLOAT3& outHitPos, XMFLOAT3& outNormal);
    bool RaycastSphere(const XMFLOAT3& origin, const XMFLOAT3& dir, float maxDist, const XMFLOAT3& center, float radius, float& outT);

    XMFLOAT3 ClampCameraAgainstAABBs(const XMFLOAT3& target, const XMFLOAT3& desiredCam, const std::vector<AABB>& colliders);
    float Dist2D(const XMFLOAT3& a, const XMFLOAT3& b);
    bool IsInForwardBox(const XMFLOAT3& origin, float yaw, float length, float halfWidth, const XMFLOAT3& pt, float ptRadius);
    inline bool IsLookingAt(const XMFLOAT3& eye, const XMFLOAT3& fwd, const XMFLOAT3& target, float maxDist, float minCos)
    {
        float dx = target.x - eye.x, dy = target.y - eye.y, dz = target.z - eye.z;
        float distSq = dx * dx + dy * dy + dz * dz;
        if (distSq < 1e-6f || distSq > maxDist * maxDist) return false;
        float invD = 1.0f / std::sqrt(distSq);
        return ((dx * fwd.x + dy * fwd.y + dz * fwd.z) * invD) >= minCos;
    }
}
