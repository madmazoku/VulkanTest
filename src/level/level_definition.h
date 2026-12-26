#pragma once

#include "level/maze_layout.h"
#include "shared/shader_interface.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace vt
{

struct ContactMaterial
{
    float staticFriction = .65f;
    float slidingFriction = .45f;
    float rollingResistance = .015f;
    float restitution = .8f;
};

inline constexpr float standardBallRadius = .40f;
inline constexpr unsigned boardTicksPerSecond = 120;
inline constexpr float lavaHeight = -4.5f * standardBallRadius;
inline constexpr float cupMaterialRadiusFactor = gpu::goalChannelRadius;
inline constexpr float throatScale = .84f;
inline constexpr float holeBevelDepth = .28f;
inline constexpr int holeCircleHalfSegments = 32;

struct BallSpec
{
    float radius = standardBallRadius;
    float mass = 0.43f;
    float inertiaRatio = 2.0f / 3.0f; // Moment of inertia / (mass * radius squared).
    ContactMaterial material;
};

enum class BoardSurface : std::uint8_t
{
    Floor = gpu::surfaceFloor,
    West = gpu::surfaceWest,
    East = gpu::surfaceEast,
    South = gpu::surfaceSouth,
    North = gpu::surfaceNorth,
    Hole = gpu::surfaceHole,
    Lava = gpu::surfaceLava,
    InnerWall = gpu::surfaceInnerWall,
    WallTop = gpu::surfaceWallTop,
    Count = gpu::surfaceCount
};

enum class BoardMaterial : std::uint8_t
{
    Smooth,
    Border,
    Hole,
    Grip,
    Cup
};

// Entries follow BoardMaterial order and rollingResistance also drives floor grain and gloss.
using SurfaceMaterials = std::array<ContactMaterial, static_cast<std::size_t>(BoardMaterial::Cup) + 1>;
inline constexpr SurfaceMaterials defaultSurfaceMaterials{{
    {.65f, .45f, .020f, .25f},  // Smooth
    {.10f, .07f, .010f, .475f}, // Border
    {.46f, .30f, .014f, .30f},  // Hole
    {.95f, .75f, .075f, .20f},  // Grip
    {.85f, .65f, .11f, .12f},   // Cup bottom
}};

struct TerrainSettings
{
    static constexpr float minScale = 6, maxScale = 32;
    float relief = 0; // Total background relief, in standard ball radii.
    float scale = 12; // Perlin lattice spacing, in standard ball radii.

    float amplitude() const
    {
        return .5f * relief * standardBallRadius;
    }
    bool operator==(const TerrainSettings&) const = default;
};

// How the ball and the ground behave. The player can change it and restart on the same layout.
struct PhysicsSettings
{
    BallSpec ball;
    SurfaceMaterials surfaces = defaultSurfaceMaterials;
    TerrainSettings terrain;
};

struct BoardMaterialRegion
{
    BoardSurface surface = BoardSurface::Floor;
    glm::vec2 center{0};
    float radius = 0;
    BoardMaterial material = BoardMaterial::Grip;
    bool operator==(const BoardMaterialRegion&) const = default;
};

inline constexpr std::size_t maxBoardMaterialRegions = gpu::materialRegionCount;
inline constexpr float boardWallThickness = .48f;
inline constexpr float boardCornerRadius = .24f;

struct BoardHole
{
    glm::vec2 center{0};
    float radius = 0; // A zero radius disables this slot.
    bool operator==(const BoardHole&) const = default;
};

struct BoardCheckpoint
{
    static constexpr float captureRadiusFactor = gpu::checkpointChannelRadius;
    glm::vec2 center{0};
    float radius = 0; // Full pad radius. A zero radius disables this slot.
    float captureRadius() const
    {
        return radius * captureRadiusFactor;
    }
    bool operator==(const BoardCheckpoint&) const = default;
};

inline constexpr std::size_t maxBoardCheckpoints = gpu::altarSiteCount - 2;

// The pad radius also sets the scale of the carving. Reserve its complete
// silhouette, including the tips of the four projecting stones (tools/bake_turf.py).
struct AltarSite
{
    glm::vec2 center;
    float radius;
    float extent = 1.84f;
    float rim = 1.105f;
    // In pad radii. The apron starts exactly at the level stone rim.
    static constexpr float apronWidth = .42f;
    float socketRadius() const
    {
        return (rim + apronWidth) * radius;
    }
    float rise() const
    {
        return .060f * radius;
    }
    float outerRadius() const
    {
        return extent * radius;
    }
    bool operator==(const AltarSite&) const = default;
};

using AltarSites = std::array<AltarSite, 2 + maxBoardCheckpoints>;

inline constexpr std::size_t elderFutharkCount = 24;
inline constexpr std::size_t altarRuneSlots = 12;
using AltarRunePhrase = std::array<std::uint8_t, altarRuneSlots>;
using AltarRunePhrases = std::array<AltarRunePhrase, 2 + maxBoardCheckpoints>;

// Choose a distinct 12-rune sequence per altar from the layout seed and stable
// site identity, independent of mesh generation or physics settings.
inline AltarRunePhrases altarRunePhrases(std::optional<std::uint32_t> layoutSeed)
{
    const std::uint32_t baseSeed = layoutSeed.value_or(0x1D20042Au);
    auto nextWord = [](std::uint32_t& state) -> std::uint32_t
    {
        state += 0x9E3779B9u;
        std::uint32_t z = state;
        z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
        z = (z ^ (z >> 13)) * 0xC2B2AE35u;
        return z ^ (z >> 16);
    };
    AltarRunePhrases result{};
    for (std::size_t site = 0; site < result.size(); ++site)
    {
        for (std::uint32_t attempt = 0;; ++attempt)
        {
            std::uint32_t state =
                baseSeed ^ (static_cast<std::uint32_t>(site + 1) * 0x6C8E9CF5u) ^ (attempt * 0x27D4EB2Du);
            std::array<std::uint8_t, elderFutharkCount> deck{};
            for (std::size_t i = 0; i < deck.size(); ++i)
                deck[i] = static_cast<std::uint8_t>(i);
            for (std::size_t i = 0; i < altarRuneSlots; ++i)
            {
                const std::size_t pick = i + (nextWord(state) % (deck.size() - i));
                std::swap(deck[i], deck[pick]);
                result[site][i] = deck[i];
            }
            bool duplicate = false;
            for (std::size_t prev = 0; prev < site; ++prev)
                duplicate |= result[prev] == result[site];
            if (!duplicate)
                break;
        }
    }
    return result;
}

// Where everything stands on the board. BoardSimulation::level() keeps the arrangement a run starts from,
// and a restart returns to it. Read walls, holes and materials of the board in play from its BoardMesh.
// To change the board, build a new mesh from an edited copy instead of modifying a layout in place.
struct LevelLayout
{
    glm::vec2 halfSize{4, 5};
    glm::vec2 start{-2.5f, -3.5f};
    glm::vec2 goal{2.5f, 3.5f};
    std::shared_ptr<const MazeLayout> maze;
    float wallHeight = 5 * standardBallRadius;
    float startHeight = 0;
    float goalDepth = 0;
    float startRadius = 0.61f;
    float goalRadius = 0.88f;
    bool raisedAltars = false;
    std::optional<std::uint32_t> floorPatternSeed;
    std::vector<BoardHole> holes;
    std::array<BoardCheckpoint, maxBoardCheckpoints> checkpoints{};
    std::array<BoardMaterialRegion, maxBoardMaterialRegions> materialRegions{};

    // Stable order for the floor, decorations and renderer.
    AltarSites altars() const
    {
        // The goal's arrows face inward and have shorter tails on the wider rim.
        AltarSites sites{{{start, startRadius, 1.84f, 1.115f}, {goal, goalRadius, 1.73f, 1.205f}}};
        for (std::size_t i = 0; i < checkpoints.size(); ++i)
            sites[2 + i] = {checkpoints[i].center, checkpoints[i].radius};
        return sites;
    }

    std::size_t checkpointCount() const
    {
        return std::ranges::count_if(checkpoints, [](const BoardCheckpoint& pad) { return pad.radius > 0; });
    }

    // Mazes are compared by identity: every generated layout owns a new one.
    bool operator==(const LevelLayout&) const = default;
};

// A playable level. Functions that need only one part should take that part.
struct LevelDefinition : LevelLayout, PhysicsSettings
{
    PhysicsSettings physicsSettings() const
    {
        return *this;
    }
    void setPhysicsSettings(const PhysicsSettings& settings)
    {
        static_cast<PhysicsSettings&>(*this) = settings;
    }
    // The inherited comparison would silently ignore the physics.
    bool operator==(const LevelDefinition&) const = delete;
};
} // namespace vt
