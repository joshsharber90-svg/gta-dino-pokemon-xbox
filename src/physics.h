#pragma once
#include "d3d_types.h"
#include <vector>

namespace physics
{
    void ResolveCircleVsAABBs(XMFLOAT3& pos, float radius, const std::vector<AABB>& boxes);
    bool ResolveCircleVsCircle(XMFLOAT3& posA, float radA, const XMFLOAT3& posB, float radB);
    XMFLOAT3 ClampCameraAgainstAABBs(const XMFLOAT3& target, const XMFLOAT3& desiredCam, const std::vector<AABB>& boxes);
    float Dist2D(const XMFLOAT3& a, const XMFLOAT3& b);
    bool IsInForwardBox(const XMFLOAT3& origin, float yaw, float maxDist, float halfWidth, const XMFLOAT3& target, float targetRadius);
    bool IsLookingAt(const XMFLOAT3& camPos, const XMFLOAT3& camForward, const XMFLOAT3& targetPos, float maxDist, float minDot);
}
