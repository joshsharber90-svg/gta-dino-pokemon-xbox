#include "physics.h"
#include <algorithm>
#include <cmath>

namespace physics
{

void ResolveCircleVsAABBs(XMFLOAT3& pos, float radius, const std::vector<AABB>& boxes)
{
    for (int iter = 0; iter < 2; ++iter)
    {
        for (const auto& b : boxes)
        {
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
                    float push = radius - d;
                    pos.x += (dx / d) * push;
                    pos.z += (dz / d) * push;
                }
                else
                {
                    // Center is inside box; push out along shortest axis
                    float left = pos.x - b.minPt.x;
                    float right = b.maxPt.x - pos.x;
                    float front = pos.z - b.minPt.z;
                    float back = b.maxPt.z - pos.z;
                    float m = std::min({ left, right, front, back });
                    if (m == left) pos.x = b.minPt.x - radius;
                    else if (m == right) pos.x = b.maxPt.x + radius;
                    else if (m == front) pos.z = b.minPt.z - radius;
                    else pos.z = b.maxPt.z + radius;
                }
            }
        }
    }
}

bool ResolveCircleVsCircle(XMFLOAT3& posA, float radA, const XMFLOAT3& posB, float radB)
{
    float dx = posA.x - posB.x;
    float dz = posA.z - posB.z;
    float minDist = radA + radB;
    float d2 = dx * dx + dz * dz;
    if (d2 < minDist * minDist)
    {
        float d = std::sqrt(std::max(d2, 1e-6f));
        float push = minDist - d;
        posA.x += (dx / d) * push;
        posA.z += (dz / d) * push;
        return true;
    }
    return false;
}

XMFLOAT3 ClampCameraAgainstAABBs(const XMFLOAT3& target, const XMFLOAT3& desiredCam, const std::vector<AABB>& boxes)
{
    XMFLOAT3 cam = desiredCam;
    float dx = cam.x - target.x;
    float dy = cam.y - target.y;
    float dz = cam.z - target.z;
    for (int step = 1; step <= 18; ++step)
    {
        float t = static_cast<float>(step) / 18.0f;
        float px = target.x + dx * t;
        float py = target.y + dy * t;
        float pz = target.z + dz * t;
        for (const auto& b : boxes)
        {
            if (px >= b.minPt.x - 0.35f && px <= b.maxPt.x + 0.35f &&
                py >= b.minPt.y && py <= b.maxPt.y + 0.35f &&
                pz >= b.minPt.z - 0.35f && pz <= b.maxPt.z + 0.35f)
            {
                float safeT = std::max(0.22f, t - 0.08f);
                return { target.x + dx * safeT, target.y + dy * safeT, target.z + dz * safeT };
            }
        }
    }
    if (cam.y < 0.7f) cam.y = 0.7f;
    return cam;
}

float Dist2D(const XMFLOAT3& a, const XMFLOAT3& b)
{
    float dx = a.x - b.x;
    float dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

bool IsInForwardBox(const XMFLOAT3& origin, float yaw, float maxDist, float halfWidth, const XMFLOAT3& target, float targetRadius)
{
    float fx = std::sin(yaw);
    float fz = std::cos(yaw);
    float rx = fz;
    float rz = -fx;
    float dx = target.x - origin.x;
    float dz = target.z - origin.z;
    float forward = dx * fx + dz * fz;
    float right = std::fabs(dx * rx + dz * rz);
    return (forward > 0.2f && forward < (maxDist + targetRadius) && right < (halfWidth + targetRadius));
}

bool IsLookingAt(const XMFLOAT3& camPos, const XMFLOAT3& camForward, const XMFLOAT3& targetPos, float maxDist, float minDot)
{
    float dx = targetPos.x - camPos.x;
    float dy = targetPos.y - camPos.y;
    float dz = targetPos.z - camPos.z;
    float d2 = dx * dx + dy * dy + dz * dz;
    if (d2 > maxDist * maxDist || d2 < 1e-4f) return false;
    float invD = 1.0f / std::sqrt(d2);
    float dot = (dx * camForward.x + dy * camForward.y + dz * camForward.z) * invD;
    return dot >= minDot;
}

} // namespace physics
