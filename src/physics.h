#include <algorithm>
#include <string>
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

    // =========================================================================
    // v3.4.0: Zero-Tangling Spatial Hash Grid (8m cells), OBB/Capsule/Multi-Sphere
    //         Colliders, Baumgarte Sequential Impulse Solver, ORCA Avoidance & Safe Sweeps
    // =========================================================================
    class SpatialHashGrid
    {
    public:
        static constexpr float kCellSize = 8.0f;
        static constexpr int   kBucketCount = 4096;

        SpatialHashGrid();
        void Clear();
        void InsertPoint(int id, float x, float z, float radius);
        void InsertAABB(int id, const AABB& b);
        void QueryRadius(float x, float z, float radius, std::vector<int>& outIds) const;
        void QueryAABB(const AABB& b, std::vector<int>& outIds) const;

    private:
        static inline int CellCoord(float v) { return static_cast<int>(std::floor(v / kCellSize)); }
        static inline uint32_t HashCell(int cx, int cz)
        {
            uint32_t h = static_cast<uint32_t>(cx) * 73856093u ^ static_cast<uint32_t>(cz) * 19349663u;
            return h & (kBucketCount - 1u);
        }
        struct Bucket
        {
            uint32_t stamp = 0;
            std::vector<int> ids;
        };
        std::vector<Bucket> m_buckets;
        uint32_t m_stamp = 1;
        mutable std::vector<uint32_t> m_dedupStamp;
        mutable uint32_t m_queryStamp = 1;
    };

    struct Capsule2D
    {
        XMFLOAT3 base = { 0, 0, 0 };
        float radius = 0.45f;
        float height = 1.75f;
    };

    struct DinoSphereChain
    {
        XMFLOAT3 pts[5] = {};
        float rads[5] = {};
        int count = 0;
    };

    struct OrcaAgent
    {
        XMFLOAT2 pos = { 0, 0 };
        XMFLOAT2 vel = { 0, 0 };
        float radius = 0.5f;
        float weight = 1.0f;
    };

    // Grid-accelerated building AABB resolution (falls back gracefully if grid is null)
    bool ResolveCircleVsAABBsGrid(XMFLOAT3& pos, float radius, const std::vector<AABB>& colliders, const SpatialHashGrid* grid, XMFLOAT3* outNormal = nullptr);

    // 2-iteration Sequential Impulse + 1.5 cm Baumgarte slop separation (eliminates vibrating/spasming!)
    void SolveImpulseSeparation(
        XMFLOAT3& posA, float& velAX, float& velAZ, float invMassA,
        XMFLOAT3& posB, float& velBX, float& velBZ, float invMassB,
        const XMFLOAT2& normal, float pen, float restitution = 0.12f);

    // Capsule-vs-Capsule (with vertical Y-range check so roof/street entities never collide!)
    bool ResolveCapsuleVsCapsule(
        Capsule2D& a, float& velAX, float& velAZ, float invMassA,
        Capsule2D& b, float& velBX, float& velBZ, float invMassB,
        float restitution = 0.08f);

    // 2D XZ Separating Axis Theorem OBB-vs-OBB for cars (exact MTV normal & penetration)
    bool ResolveOBBVsOBB(
        const XMFLOAT3& cA, float yawA, float halfWA, float halfLA,
        const XMFLOAT3& cB, float yawB, float halfWB, float halfLB,
        XMFLOAT2& outNormal, float& outPen);

    // Animated Multi-Sphere Chain for large dinosaurs (torso, head/neck, tail, and flyer wings)
    DinoSphereChain BuildDinoSphereChain(const XMFLOAT3& pos, float yaw, float scale, bool isFlyer, float animPhase);
    bool ResolveDinoChainVsAABBs(XMFLOAT3& pos, float yaw, float scale, bool isFlyer, float animPhase, const std::vector<AABB>& colliders, const SpatialHashGrid* grid);
    bool ResolveDinoChainVsOBB(XMFLOAT3& pos, float yaw, float scale, bool isFlyer, float animPhase, const XMFLOAT3& obbCenter, float obbYaw, float halfW, float halfL, XMFLOAT2* outNormal = nullptr, float* outPen = nullptr);

    // 2D ORCA / reciprocal velocity obstacle local steering (zero crowd/traffic tangling)
    XMFLOAT2 ComputeOrcaVelocity(const OrcaAgent& self, const std::vector<OrcaAgent>& neighbors, XMFLOAT2 prefVel, float maxSpeed, float timeHorizon = 1.5f);

    // 8-slot spiral safe-dismount & spawn clearance sweep (never clips into walls, roofs, or cars!)
    XMFLOAT3 FindSafeClearanceSpot(
        const XMFLOAT3& anchor, float yaw, float entityRadius,
        const std::vector<AABB>& colliders, const SpatialHashGrid* bldGrid,
        const std::vector<XMFLOAT3>& obstacleCenters, const std::vector<float>& obstacleRadii);

    inline bool IsLookingAt(const XMFLOAT3& eye, const XMFLOAT3& fwd, const XMFLOAT3& target, float maxDist, float minCos)
    {
        float dx = target.x - eye.x, dy = target.y - eye.y, dz = target.z - eye.z;
        float distSq = dx * dx + dy * dy + dz * dz;
        if (distSq < 1e-6f || distSq > maxDist * maxDist) return false;
        float invD = 1.0f / std::sqrt(distSq);
        return ((dx * fwd.x + dy * fwd.y + dz * fwd.z) * invD) >= minCos;
    }

// v2.5: Deterministic Realistic Rolling Oklahoma City Terrain Elevation!
// Leveled inside Downtown core, instanced Paycom Coliseum (x>1800) & walkable interiors (x<-1800).
inline float GetRawTerrainHeight(float x, float z)
{
    if (x > 1600.0f || x < -1600.0f) return 0.0f; // Instanced Arena & House/Building Interiors
    // Smooth blend out from flat Downtown core (|x|<200, |z|<200) so plazas & Paycom sit level
    float rCore = std::sqrt(x * x + z * z);
    float coreMask = std::clamp((rCore - 210.0f) / 140.0f, 0.0f, 1.0f);
    // Gentle rolling Oklahoma hills (Heritage Hills north, Capitol Hill south, East/West ridges)
    float hills =
        std::sin(x * 0.0042f + 0.6f) * std::cos(z * 0.0038f - 0.3f) * 5.2f +
        std::sin(x * 0.0095f - z * 0.0085f) * 2.1f +
        std::clamp((-z - 450.0f) * 0.0065f, 0.0f, 6.0f); // North OKC / Capitol / Heritage Hills rise
    // Oklahoma River valley dip around z = +245m
    float dRiver = std::fabs(z - 245.0f);
    float riverDip = -3.2f * std::exp(-(dRiver * dRiver) / (58.0f * 58.0f));
    return hills * coreMask + riverDip * std::clamp((std::fabs(x) - 40.0f) / 80.0f, 0.25f, 1.0f);
}

inline float GetTerrainHeight(float x, float z)
{
    if (x > 1600.0f || x < -1600.0f) return 0.0f;
    float h = GetRawTerrainHeight(x, z);
    // Smooth flat-pad leveling for paved dealership lots & OKC Customs Garage so lots sit 100% flush!
    struct FlatPad { float px, pz, rFlat, rBlend; };
    static const FlatPad kPads[4] = {
        {  90.0f, -450.0f, 28.0f, 56.0f }, // Bob Moore Auto Group
        {  90.0f,  450.0f, 28.0f, 56.0f }, // Fowler CDJR (I-240)
        { -90.0f,  450.0f, 28.0f, 56.0f }, // Coast to Coast Motors
        { 260.0f,  180.0f, 24.0f, 48.0f }  // OKC Customs Car Mod Garage
    };
    for (const auto& pad : kPads)
    {
        float dx = x - pad.px, dz = z - pad.pz;
        float d = std::sqrt(dx * dx + dz * dz);
        if (d < pad.rBlend)
        {
            float t = std::clamp((d - pad.rFlat) / (pad.rBlend - pad.rFlat), 0.0f, 1.0f);
            float s = t * t * (3.0f - 2.0f * t);
            float padH = GetRawTerrainHeight(pad.px, pad.pz);
            h = padH * (1.0f - s) + h * s;
        }
    }
    return h;
}

// v4.3.0: Single-Source-of-Truth Road/Sidewalk/Terrain Surface Constants shared by BOTH
// visual road/sidewalk ribbons (city_world.cpp) AND physics grounding (GetSurfaceHeight)!
static constexpr float kRoadSurfaceLift     = 0.065f;
static constexpr float kSidewalkSurfaceLift = 0.135f;
static constexpr float kCurbSurfaceLift     = 0.160f;
static constexpr float kRoadHalfWidth       = 13.0f;
static constexpr float kSidewalkOuterHalf   = 18.2f;
static constexpr float kI40RampX[4]         = { -540.6f, -270.3f, 0.0f, 269.1f }; // 1:1 OKC I-40 exits
static constexpr float kOkcRoadCoords[15]   = {
    -982.2f, -810.8f, -675.6f, -540.6f, -406.5f, -270.3f, -136.2f,
       0.0f,  134.1f,  269.1f,  404.3f,  539.4f,  673.5f,  809.7f, 980.0f
};
// v4.3.0 fix: Oklahoma River (E-W) and Bricktown density canal (N-S) water corridors, shifted
// into the middle of 1:1 blocks so they never overlap a 1:1 road (old z=268 / x=134 sat on
// roads z=269.1 / x=134.1). River: block between z=134.1 and z=269.1. Canal: block between
// x=0 and x=134.1, segment between z=-406.5 and z=-270.3 (clear of buildings).
static constexpr float kOklahomaRiverZ        = 185.0f;
static constexpr float kOklahomaRiverHalfW    = 17.0f;
static constexpr float kBricktownCanalX       = 67.5f;
static constexpr float kBricktownCanalZ       = -338.4f;
static constexpr float kBricktownCanalHalfW   = 6.0f;
static constexpr float kBricktownCanalHalfLen = 42.0f;

inline float GetGroundRoadSurfaceLift(float x, float z)
{
    if (std::fabs(x) > 1125.0f || std::fabs(z) > 1125.0f) return 0.0f;
    float minD = 1e9f;
    for (float rc : kOkcRoadCoords)
    {
        minD = std::min(minD, std::fabs(x - rc));
        minD = std::min(minD, std::fabs(z - rc));
    }
    if (minD <= kRoadHalfWidth) return kRoadSurfaceLift;
    if (minD <= kSidewalkOuterHalf) return kSidewalkSurfaceLift;
    return 0.0f;
}

// v4.3.0: Unified Ground/Road/Sidewalk + Elevated I-40 Surface Height (preserves GetRoofSupportY rooftops & flying!)
inline float GetSurfaceHeight(float x, float z, float currentY)
{
    if (x > 1600.0f || x < -1600.0f) return 0.0f;
    float gY = GetTerrainHeight(x, z);
    // Elevated I-40 Crosstown Deck (z = 112..138, x = -1100..+1100, deck = gY + 7.2m)
    float deckY = gY + 7.2f;
    if (x >= -1100.0f && x <= 1100.0f && z >= 112.0f && z <= 138.0f)
    {
        if (currentY >= deckY - 2.6f) return deckY;
    }
    // 4 Real OKC Sloped On/Off-Ramps along I-40 (x near -360, -180, 0, +180; z = 138..180 slopes down to ground!)
    const float (&kExitX)[4] = kI40RampX;
    for (float ex : kExitX)
    {
        if (std::fabs(x - (ex + 14.0f)) <= 7.5f && z >= 136.0f && z <= 182.0f)
        {
            float t = std::clamp((182.0f - z) / 44.0f, 0.0f, 1.0f); // 0 at street, 1 at elevated deck
            float rampY = gY + t * 7.2f;
            if (currentY >= rampY - 2.4f) return rampY;
        }
    }
    return gY + GetGroundRoadSurfaceLift(x, z);
}

// =========================================================================
// v4.0.0: Articulated Knockdown Ragdoll / Spring-Collapse & Aerodynamic Flight
// =========================================================================
struct RagdollState
{
    bool  active = false;
    bool  settled = false;
    float pelvisY = 0.0f;
    float torsoPitch = 0.0f;
    float torsoRoll = 0.0f;
    float pitchVel = 0.0f;
    float rollVel = 0.0f;
    float armLAngle = 0.0f;
    float armRAngle = 0.0f;
    float legLAngle = 0.0f;
    float legRAngle = 0.0f;
    float bounceCount = 0.0f;
};

void InitKnockdownRagdoll(RagdollState& rd, float impulseX, float impulseZ, float upwardVel);
void StepKnockdownRagdoll(
    RagdollState& rd,
    XMFLOAT3& pos,
    float& velX,
    float& velY,
    float& velZ,
    float groundY,
    float dt,
    const std::vector<AABB>& colliders,
    const SpatialHashGrid* bldGrid = nullptr);

struct AerodynamicFlightInput
{
    XMFLOAT3 pos = { 0, 0, 0 };
    float velX = 0.0f;
    float velY = 0.0f;
    float velZ = 0.0f;
    float pitch = 0.0f;
    float roll = 0.0f;
    float steerX = 0.0f;
    float throttleZ = 0.0f;
    float groundY = 0.0f;
    float maxClimbSpeed = 12.0f;
    float maxAltitude = 340.0f;
    bool  holdFlap = false;
    bool  holdDive = false;
    bool  sprinting = false;
    bool  isFlying = false;
};

struct AerodynamicFlightOutput
{
    float velY = 0.0f;
    float pitch = 0.0f;
    float roll = 0.0f;
    float speedMul = 1.0f;
    float thermalLift = 0.0f;
    bool  inThermal = false;
    bool  stalling = false;
    bool  landingFlare = false;
    bool  touchdown = false;
};

float ComputeDowntownThermalUpdraft(float x, float z, float altitude);
AerodynamicFlightOutput ComputeAerodynamicFlight(const AerodynamicFlightInput& in, float dt);

// v2.5: Real Oklahoma City Street & District Compass Name for HUD!
inline std::string GetOkcStreetAndDistrict(float x, float z, float y)
{
    if (x > 1600.0f) return "PAYCOM CENTER COLISEUM - BATTLE ARENA";
    if (x < -1600.0f) return "INTERIOR - OKLAHOMA CITY";
    if (z >= 110.0f && z <= 140.0f && y > GetTerrainHeight(x, z) + 4.5f)
        return "I-40 CROSSTOWN (ELEVATED) - DOWNTOWN OKC";
    const char* street = "N BROADWAY AVE";
    if (z > 400.0f) street = "SE 83RD ST / I-240";
    else if (z > 270.0f) street = "SW 29TH ST";
    else if (z > 165.0f) street = "OKLAHOMA RIVER BLVD";
    else if (z > 80.0f) street = "S SHIELDS BLVD";
    else if (z > -40.0f) street = "RENO AVE";
    else if (z > -240.0f) street = "ROBINSON AVE";
    else if (z > -520.0f) street = "NW 10TH ST";
    else if (z > -900.0f) street = "NW 23RD ST";
    else street = "LINCOLN BLVD";

    const char* district = "DOWNTOWN OKC";
    if (z < -920.0f) district = "STATE CAPITOL / PASEO";
    else if (z < -480.0f && x < -200.0f) district = "HERITAGE HILLS / MESTA PARK";
    else if (z < -340.0f && x > 200.0f) district = "DEEP DEUCE / OU HEALTH";
    else if (z < -300.0f) district = "AUTOMOBILE ALLEY / MIDTOWN";
    else if (x < -620.0f) district = "WHEELER DISTRICT / FILM ROW";
    else if (x > 620.0f) district = "INNOVATION DISTRICT / ZOO";
    else if (x > 160.0f && z < 160.0f) district = "BRICKTOWN";
    else if (z > 360.0f && x > -40.0f) district = "SOUTH OKC / WD DISTRIBUTING";
    else if (z > 260.0f) district = "CAPITOL HILL / I-240";
    else if (z > 120.0f) district = "SCISSORTAIL PARK / RIVER";
    return std::string(street) + "  -  " + district;
}

}
