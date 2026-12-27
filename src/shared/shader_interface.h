#ifndef VULKANTEST_SHADER_INTERFACE_H
#define VULKANTEST_SHADER_INTERFACE_H

// Included by both C++ and GLSL. Holds every constant and block layout that the two must agree on.
// Keep vec3, vec4, mat4 and structure members on 16-byte offsets and vec2 members on 8-byte offsets:
// C++ does not insert the GLSL padding.
#ifdef __cplusplus
#include <cstddef>
#include <cstdint>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#define SHARED_CONST inline constexpr
namespace vt::gpu
{
using glm::ivec2;
using glm::ivec4;
using glm::mat4;
using glm::uvec2;
using glm::vec2;
using glm::vec3;
using glm::vec4;
using uint = std::uint32_t;
#else
#define SHARED_CONST const
#endif

// The ball never changes its size. In metres, like every length on the board.
SHARED_CONST float ballRadius = 0.40f;

// Board surfaces in drawing order. The values index BoardSurface.
SHARED_CONST int surfaceFloor = 0;
SHARED_CONST int surfaceFrame = 1;
SHARED_CONST int surfaceHole = 2;
SHARED_CONST int surfaceLava = 3;
SHARED_CONST int surfaceInnerWall = 4;
SHARED_CONST int surfaceWallTop = 5;
SHARED_CONST int surfaceCount = 6;

// Shading modes in DrawData::mode.
SHARED_CONST int drawBeacon = 0;
SHARED_CONST int drawSurface = 1; // DrawData::surface selects the board surface.
SHARED_CONST int drawFootball = 2;
SHARED_CONST int drawLavaGlow = 3;
SHARED_CONST int drawSky = 4;

// Covers of the materials. The values index FloorCover.
SHARED_CONST int coverPlain = 0; // One color.
SHARED_CONST int coverLawn = 1;
SHARED_CONST int coverGravel = 2;

// Places of the altars in SceneData::altars. Checkpoint i takes firstCheckpointSite + i.
SHARED_CONST int startSite = 0;
SHARED_CONST int goalSite = 1;
SHARED_CONST int firstCheckpointSite = 2;
SHARED_CONST int altarSiteCount = 4;

SHARED_CONST float materialReach = 0.5f; // The map measures distances to a border up to this one, in metres.
SHARED_CONST int lavaLightSide = 16;     // Tiles of the pit light grid along each axis.
SHARED_CONST int trailCapacity = 32;
SHARED_CONST int trailBlock = 8; // Trail segments under one bounding box.
SHARED_CONST int ballLightSlices = 4;

// The visibility mask keeps the age of a memory in 8 bits. The largest age means unexplored or forgotten.
SHARED_CONST int fogStepsPerHalfLife = 32;
SHARED_CONST int fogExpiredAge = 255;

#include "altar_shape.h"
#include "texture_layers.h"

// Descriptor bindings of the board shaders.
SHARED_CONST int sceneBinding = 0;
SHARED_CONST int shadowMapBinding = 1;
SHARED_CONST int materialMapBinding = 2;
SHARED_CONST int sightMaskBinding = 3;
SHARED_CONST int skyBinding = 4;
SHARED_CONST int contactMapBinding = 5;  // Blurred contact field.
SHARED_CONST int geometryMapBinding = 6; // The same field before blurring.
SHARED_CONST int ballLightBinding = 7;
SHARED_CONST int lavaLightsBinding = 8;
SHARED_CONST int gardenBinding = 9;
SHARED_CONST int gardenGridBinding = 10;
SHARED_CONST int materialLooksBinding = 11;

// Descriptor bindings of the final composition.
SHARED_CONST int presentSceneBinding = 0;
SHARED_CONST int presentDepthBinding = 1;
SHARED_CONST int presentSightBinding = 2;
SHARED_CONST int presentBloomBinding = 3;

// The only image read by a blur or bloom pass.
SHARED_CONST int sourceBinding = 0;

// Placement and state of one altar. Its carved shape is baked, see altar_shape.h.
struct AltarData
{
    vec2 center;
    float radius;    // Zero for a missing altar.
    float progress;  // Capture from 0 to 1.
    vec3 tint;       // Linear.
    float highlight; // 1 on the start while it is the respawn point, and on a visited checkpoint.
    uvec2 runes;     // Six glyphs of 5 bits in each word.
    float capture;   // 1 while the ball is in the capture zone, 2 on a completed goal.
    float pulse;     // Brief surge, dip and lock on completion.
};

// How to draw one material of the board.
struct MaterialLook
{
    vec3 color; // Linear. The color of a plain cover or the tint of gravel.
    int cover;  // One of the cover constants.
    float coarseness;
    float reserved[3];
};

// How to read the visibility mask. Distances are in metres.
struct SightMapping
{
    vec2 scale;          // Texture coordinates per metre.
    float wallHalfWidth; // Full visibility up to this distance from the visible area.
    float reach;         // No direct visibility beyond it. The mask stores distances as fractions of it.
};

// The end of one segment of the grass trail. The segment begins at the previous point.
struct TrailPoint
{
    vec2 position;
    float age;            // In recovery periods.
    float inverseLength2; // Reciprocal squared length. Zero starts a new stroke.
};

struct TrailBounds
{
    vec2 low;
    vec2 high;
};

// Static header and entries of the rotated plant-group storage buffer (std430).
struct GardenHeader
{
    vec4 transform; // Board offset XY and the scaled rotation's first column.
    ivec4 bounds;   // First cell and cell counts in the rotated grid.
};

struct GardenGroup
{
    vec2 center;
    float width; // Zero reserves a patch without planting it.
    uint bits;   // Packed atlas/turn/flower/density bits.
#ifdef __cplusplus
    bool operator==(const GardenGroup&) const = default;
#endif
};

// One disk entry in the lava-light storage buffer (std430).
struct LavaLightDisk
{
    vec2 center;
    float throatZ;
    float radius;
#ifdef __cplusplus
    bool operator==(const LavaLightDisk&) const = default;
#endif
};

// Shared by every draw of the main pass. Material and marker colors are linear.
// Flags are 0 or 1. Lengths are in metres.
struct SceneData
{
    // Camera and light.
    mat4 viewProjection;
    mat4 lightViewProjection;
    mat4 worldToBoard;
    vec3 lightDirection;   // World-space direction towards the light.
    float shadowTexelSize; // Metres.
    vec3 eye;
    float shadowSlopeScale; // Receiver slope to depth offset.
    vec3 roomUp;
    float skyBrightness;

    // Board and floor.
    vec2 boardSize;
    float lavaLevel;
    int cupMaterial; // The material of the goal cup.
    float cupRadius;
    float gravelRadius; // Also the half-width of the blend between two materials.
    float frameHalfWidth;
    float cornerRadius; // Inner corners of the frame.
    float wallHeight;
    float throatScale;     // Radius of the throat of a pit, in pit radii.
    float lavaLightReach;  // In pit radii.
    float contactScale;    // Texture coordinates of the contact map per metre.
    ivec2 materialMapSize; // Nodes along each axis.
    vec2 reserved;
    AltarData altars[altarSiteCount];
    SightMapping sight;

    // Lava and sky.
    vec2 lavaImpact;
    float lavaFlash;
    float seconds; // Ambient animation time.
    vec2 skyOffset;
    vec2 galaxySpin;
    float cloudDrift;
    float meteorLight;
    vec2 meteorHead;
    vec2 meteorDirection; // Unit length.
    vec2 framebufferSize;

    // Ball.
    vec3 ballCenter;  // In board space.
    float ballRadius; // The constant, or zero to disable the shadow and reflections of the ball.
    vec3 ballColor;
    int ballPanels; // Flag: football panels.
    float ballRoughness;
    float ballMetallic;
    vec2 ballLightSize; // Texels in one slice of the directional map.
    mat4 boardToBall;   // Inverse of the rotation applied to the football panels.

    int trailCount;
    float trailScale;                                    // Inverse footprint radius.
    int linearShadows;                                   // Flag: the shadow map supports linear filtering.
    int wireframe;                                       // Flag.
    TrailBounds trailBounds[trailCapacity / trailBlock]; // One for each group of segments.
    TrailPoint trailPoints[trailCapacity];
};

struct DrawData
{
    mat4 model;
    vec4 color;
    int mode;    // One of the draw constants.
    int surface; // One of the surface constants, only for drawSurface.
    vec2 reserved;
};

struct HeatData
{
    mat4 clipToBoard;
    SightMapping sight;
    vec3 mouth;   // Center of the pit at the floor, in board space.
    float radius; // Zero copies the unmodified scene.
    vec3 rise;    // Column of hot air, against gravity.
    float spread; // Growth of the radius over the column.
    float seconds;
    float pixels; // Largest displacement.
    float flash;
    float lavaLevel;
};

struct BloomData
{
    vec2 srcTexel;
    vec2 dstInvSize;
    vec2 tuning; // Downsample: threshold and knee. Upsample: tent radius and weight.
};

struct ContactData
{
    float inverseSpan;
    float wallHeight;
    float wall;
};

struct MaskData
{
    SightMapping sight;
    vec2 origin; // The viewer, in board space.
    vec2 reserved;
};
SHARED_CONST int fogAgeOffset = 32; // The fade pass writes one float after MaskData.

#ifdef __cplusplus
// The first member of each group of four scalars. The members between them fill 16 bytes each.
#define VT_ALIGNED(type, member) static_assert(offsetof(type, member) % 16 == 0)
VT_ALIGNED(SceneData, lightDirection);
VT_ALIGNED(SceneData, eye);
VT_ALIGNED(SceneData, roomUp);
VT_ALIGNED(SceneData, boardSize);
VT_ALIGNED(SceneData, altars);
VT_ALIGNED(SceneData, sight);
VT_ALIGNED(SceneData, lavaImpact);
VT_ALIGNED(SceneData, skyOffset);
VT_ALIGNED(SceneData, ballCenter);
VT_ALIGNED(SceneData, ballColor);
VT_ALIGNED(SceneData, ballRoughness);
VT_ALIGNED(SceneData, boardToBall);
VT_ALIGNED(SceneData, trailBounds);
VT_ALIGNED(SceneData, trailPoints);
VT_ALIGNED(HeatData, sight);
VT_ALIGNED(HeatData, mouth);
VT_ALIGNED(HeatData, rise);
VT_ALIGNED(HeatData, seconds);
VT_ALIGNED(AltarData, tint);
VT_ALIGNED(AltarData, runes);
VT_ALIGNED(GardenHeader, bounds);
#undef VT_ALIGNED
static_assert(sizeof(SceneData) % 16 == 0 && sizeof(MaterialLook) == 32 && sizeof(AltarData) == 48 &&
              sizeof(SightMapping) == 16 && sizeof(TrailPoint) == 16 && sizeof(TrailBounds) == 16);
static_assert(sizeof(GardenHeader) == 32 && sizeof(GardenGroup) == 16 && sizeof(LavaLightDisk) == 16 &&
              offsetof(GardenGroup, width) == 8 && offsetof(GardenGroup, bits) == 12 &&
              offsetof(LavaLightDisk, throatZ) == 8 && offsetof(LavaLightDisk, radius) == 12);
static_assert(sizeof(HeatData) == 128 && sizeof(DrawData) == 96 && sizeof(BloomData) == 24 &&
              sizeof(ContactData) == 12 && sizeof(MaskData) == fogAgeOffset);
} // namespace vt::gpu
#endif

#endif
