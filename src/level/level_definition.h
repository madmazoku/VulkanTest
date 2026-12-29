#pragma once

#include "level/board_object.h"
#include "level/contour.h"
#include "level/maze_layout.h"
#include "shared/board_constants.h"
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <memory>
#include <optional>
#include <stdexcept>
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

enum class SolidFinish : std::uint8_t
{
    Plain = gpu::solidPlain,
    Masonry = gpu::solidMasonry
};

// What a surface of the board is made of, for the ball, the hand and the eye. The shaders take the look
// of the floor from here and never derive it from the contact. Two kinds of the same covering are two of
// these.
struct SurfaceMaterial
{
    ContactMaterial contact;
    float grain = 0;         // How strongly rolling over it is felt, from 0 to 1.
    bool keepsTrail = false; // The ball leaves a fading trail, as on grass.
    FloorCover cover = FloorCover::Plain;
    glm::vec3 color{1}; // In sRGB. Paints a plain cover and the sides of a pit, tints the stones of gravel.
    float coarseness = gpu::defaultCoarseness; // Smooth and glossy (0) to coarse and matte (1).
    SolidFinish solidFinish = SolidFinish::Plain;
    bool operator==(const SurfaceMaterial&) const = default;
};

// Lengths are in metres, times in seconds. Boards are built for a ball of this size.
using gpu::ballRadius;
inline constexpr unsigned boardTicksPerSecond = 120;
inline constexpr float lavaHeight = -1.8f;
inline constexpr float defaultWallHeight = 2.f;
static_assert(defaultWallHeight > 2.5f * ballRadius, "A hop lifts the ball by 1.5 radii, below the wall top");
inline constexpr float throatScale = .84f;
inline constexpr float holeBevelDepth = .28f;
inline constexpr int holeCircleHalfSegments = 32;

struct BallSpec
{
    float mass = 0.43f;
    float inertiaRatio = 2.0f / 3.0f; // Moment of inertia / (mass * ballRadius squared).
    ContactMaterial material;
    bool operator==(const BallSpec&) const = default;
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
    Lawn,
    Border,
    Hole,
    Gravel,
    Cup,
    Stone // The slabs and arrows of the altars.
};

// Defaults for geometry builders. Individual faces can use other materials.
struct SolidMaterialIds
{
    BoardMaterial frame = BoardMaterial::Border;
    BoardMaterial partition = BoardMaterial::Border;
    BoardMaterial crown = BoardMaterial::Border;
    BoardMaterial shaft = BoardMaterial::Hole;
    BoardMaterial lava = BoardMaterial::Hole;

    BoardMaterial forSurface(BoardSurface surface) const
    {
        switch (surface)
        {
        case BoardSurface::Floor:
            return BoardMaterial::Lawn; // The actual material comes from the floor map.
        case BoardSurface::Frame:
            return frame;
        case BoardSurface::InnerWall:
            return partition;
        case BoardSurface::WallTop:
            return crown;
        case BoardSurface::Hole:
            return shaft;
        case BoardSurface::Lava:
            return lava;
        case BoardSurface::Count:
            break;
        }
        throw std::invalid_argument("Unknown board surface");
    }
    bool operator==(const SolidMaterialIds&) const = default;
};

// The table of a board. BoardMaterial numbers its first entries, a board can add more.
using SurfaceMaterials = std::vector<SurfaceMaterial>;
inline SurfaceMaterials defaultMaterials()
{
    using enum FloorCover;
    return {
        {{.65f, .45f, .020f, .25f}, .133f, true, Lawn, {1, 1, 1}, .0485926f}, // Lawn
        {{.10f, .07f, .010f, .475f},
         .067f,
         false,
         Plain,
         {gpu::wallBaseRed, gpu::wallBaseGreen, gpu::wallBaseBlue},
         gpu::defaultCoarseness,
         SolidFinish::Masonry},                                                         // Border
        {{.46f, .30f, .014f, .30f}, .093f, false, Plain, {.26f, .22f, .20f}},           // Hole
        {{.95f, .75f, .075f, .20f}, .5f, false, Gravel, {1, 1, 1}, .5f},                // Gravel
        {{.85f, .65f, .11f, .12f}, .733f, false, Plain, {.40f, .34f, .19f}, .8245926f}, // Cup bottom
        // Rolls like the lawn but keeps no trail. altar.glsl draws it with the carving of each altar.
        {{.65f, .45f, .020f, .25f}, .133f, false, Plain, {.42f, .41f, .40f}}, // Stone
    };
}

inline const SurfaceMaterial& materialIn(const SurfaceMaterials& table, BoardMaterial material)
{
    return table[static_cast<std::size_t>(material)];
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
    bool operator==(const PhysicsSettings&) const = default;
};

// Parts of the floor with a material of their own. A point is inside when it is inside an odd number
// of the contours, so a contour within another one leaves an opening.
struct MaterialRegion
{
    BoardMaterial material = BoardMaterial::Gravel;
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
    float radius = 0; // Must be positive.
    bool operator==(const BoardHole&) const = default;
};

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
    SolidMaterialIds solidMaterials{};
    std::vector<MaterialRegion> materialRegions; // Later ones cover earlier ones. The rest is lawn.

    // Mazes and objects are compared by identity: every generated layout owns new ones.
    bool operator==(const LevelLayout&) const = default;
};

// A playable level. Functions that need only one part should take that part.
struct LevelDefinition
{
    LevelLayout layout{};
    PhysicsSettings physics{};

    bool operator==(const LevelDefinition&) const = default;
};
} // namespace vt
