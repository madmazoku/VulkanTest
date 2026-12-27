#pragma once

#include "level/board_object.h"
#include "level/contour.h"
#include "level/maze_layout.h"
#include "shared/shader_interface.h"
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
    bool operator==(const ContactMaterial&) const = default;
};

// The drawing of a surface. The shader has its own code for each cover.
enum class FloorCover : std::uint8_t
{
    Plain = gpu::coverPlain,
    Lawn = gpu::coverLawn,
    Gravel = gpu::coverGravel
};

// What a surface of the board is made of, for the ball, the hand and the eye. The shaders take the look
// of the floor from here and never derive it from the contact. Two kinds of the same covering are two of
// these.
struct SurfaceMaterial
{
    ContactMaterial contact;
    float grain = 0;         // How strongly rolling over it is felt, from 0 to 1.
    bool keepsTrail = false; // The ball leaves a fading trail, as on grass.
    float coarseness = 1.f / 3; // From 0, smooth and glossy, to 1, coarse and matte. Only for the look.
    FloorCover cover = FloorCover::Plain;
    glm::vec3 color{1}; // In sRGB. Paints a plain cover and the sides of a pit, tints the stones of gravel.
    bool operator==(const SurfaceMaterial&) const = default;
};

// Lengths are in metres, times in seconds. Boards are built for a ball of this size.
using gpu::ballRadius;
inline constexpr unsigned boardTicksPerSecond = 120;
inline constexpr float lavaHeight = -1.8f;
inline constexpr float defaultWallHeight = 2.f;
static_assert(defaultWallHeight > 2.5f * ballRadius, "A hop lifts the ball by 1.5 radii, below the wall top");
inline constexpr float cupMaterialRadiusFactor = gpu::goalChannelRadius;
inline constexpr float throatScale = .84f;
inline constexpr float holeBevelDepth = .28f;
inline constexpr int holeCircleHalfSegments = 32;

struct BallSpec
{
    float mass = 0.43f;
    float inertiaRatio = 2.0f / 3.0f; // Moment of inertia / (mass * ballRadius squared).
    ContactMaterial material;
};

enum class BoardSurface : std::uint8_t
{
    Floor = gpu::surfaceFloor,
    Frame = gpu::surfaceFrame, // Sides of the outer wall.
    Hole = gpu::surfaceHole,
    Lava = gpu::surfaceLava,
    InnerWall = gpu::surfaceInnerWall,
    WallTop = gpu::surfaceWallTop,
    Count = gpu::surfaceCount
};

// A place in LevelLayout::materials.
enum class BoardMaterial : std::uint8_t
{
    Smooth,
    Border,
    Hole,
    Grip,
    Cup
};

// The table of a board. BoardMaterial numbers its first entries, a board can add more.
using SurfaceMaterials = std::vector<SurfaceMaterial>;
inline SurfaceMaterials defaultMaterials()
{
    using enum FloorCover;
    return {
        {{.65f, .45f, .020f, .25f}, .133f, true, Lawn, {1, 1, 1}, .0485926f},           // Smooth
        {{.10f, .07f, .010f, .475f}, .067f, false, Plain, {.23f, .38f, .45f}},          // Border
        {{.46f, .30f, .014f, .30f}, .093f, false, Plain, {.26f, .22f, .20f}},           // Hole
        {{.95f, .75f, .075f, .20f}, .5f, false, Gravel, {1, 1, 1}, .5f},                // Grip
        {{.85f, .65f, .11f, .12f}, .733f, false, Plain, {.40f, .34f, .19f}, .8245926f}, // Cup bottom
    };
}

struct TerrainSettings
{
    static constexpr float maxRelief = .8f;
    static constexpr float minScale = 2.4f, maxScale = 12.8f;
    float relief = 0;   // From the lowest to the highest ground.
    float scale = 4.8f; // Perlin lattice spacing.

    float amplitude() const
    {
        return .5f * relief;
    }
    bool operator==(const TerrainSettings&) const = default;
};

// The ball and the ground under it. The player can change it and restart on the same layout.
struct PhysicsSettings
{
    BallSpec ball;
    TerrainSettings terrain;
};

// Parts of the floor with a material of their own. A point is inside when it is inside an odd number
// of the contours, so a contour within another one leaves an opening.
struct MaterialRegion
{
    BoardMaterial material = BoardMaterial::Grip;
    std::vector<std::vector<glm::vec2>> contours;
    bool operator==(const MaterialRegion&) const = default;
};

inline MaterialRegion circleRegion(glm::vec2 center, float radius, BoardMaterial material)
{
    return {material, {circleContour(center, radius, circleDirections(64))}};
}

inline constexpr float boardWallThickness = .48f;
inline constexpr float boardCornerRadius = .24f;

struct BoardHole
{
    glm::vec2 center{0};
    float radius = 0; // A zero radius disables this slot.
    bool operator==(const BoardHole&) const = default;
};

inline constexpr std::size_t elderFutharkCount = 24;
inline constexpr std::size_t altarRuneSlots = 12;
using AltarRunePhrase = std::array<std::uint8_t, altarRuneSlots>;
using AltarRunePhrases = std::array<AltarRunePhrase, gpu::altarSiteCount>;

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
    glm::vec2 spawn{-2.5f, -3.5f}; // Where the ball appears on a board without a start altar.
    BoardObjects objects;          // Everything fixed to the board. The order is stable.
    std::shared_ptr<const MazeLayout> maze;
    float wallHeight = defaultWallHeight;
    std::optional<std::uint32_t> floorPatternSeed;
    std::vector<BoardHole> holes;
    SurfaceMaterials materials = defaultMaterials();
    std::vector<MaterialRegion> materialRegions; // Later ones cover earlier ones. The rest is Smooth.

    std::size_t checkpointCount() const;

    // Mazes and objects are compared by identity: every generated layout owns new ones.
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
