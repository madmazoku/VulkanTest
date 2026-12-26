#ifndef VULKANTEST_SHADER_INTERFACE_H
#define VULKANTEST_SHADER_INTERFACE_H

// Included by both C++ and GLSL. Holds every constant and block layout that the two must agree on.
// Keep vec3, vec4 and mat4 members on 16-byte offsets: C++ does not insert the GLSL padding.
#ifdef __cplusplus
#include <cstddef>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#define SHARED_CONST inline constexpr
namespace vt::gpu
{
using glm::mat4;
using glm::uvec2;
using glm::vec2;
using glm::vec3;
using glm::vec4;
#else
#define SHARED_CONST const
#endif

// Board surfaces in drawing order. The values index BoardSurface.
SHARED_CONST int surfaceFloor = 0;
SHARED_CONST int surfaceFrame = 1;
SHARED_CONST int surfaceHole = 2;
SHARED_CONST int surfaceLava = 3;
SHARED_CONST int surfaceInnerWall = 4;
SHARED_CONST int surfaceWallTop = 5;
SHARED_CONST int surfaceCount = 6;

// Shading modes in DrawData::options.x.
SHARED_CONST int drawBeacon = 0;
SHARED_CONST int drawSurface = 1; // DrawData::options.y selects the board surface.
SHARED_CONST int drawFootball = 2;
SHARED_CONST int drawLavaGlow = 3;
SHARED_CONST int drawSky = 4;

// Finishes in the alpha channel of SceneData::regionAppearance.
SHARED_CONST float finishPlain = 0.0f;
SHARED_CONST float finishSmooth = 1.0f;
SHARED_CONST float finishRough = 2.0f;
SHARED_CONST float finishCup = 3.0f;

// Places of the altars in SceneData::altars. Checkpoint i takes firstCheckpointSite + i.
SHARED_CONST int startSite = 0;
SHARED_CONST int goalSite = 1;
SHARED_CONST int firstCheckpointSite = 2;
SHARED_CONST int altarSiteCount = 4;

SHARED_CONST int materialRegionCount = 4;
SHARED_CONST int floorPatternSide = 32; // Nodes of the gravel lattice along each axis.
SHARED_CONST int lavaLightSide = 16;    // Tiles of the pit light grid along each axis.
SHARED_CONST int trailCapacity = 32;
SHARED_CONST int trailBlock = 8; // Trail segments under one bounding box.
SHARED_CONST int ballLightSlices = 4;

#include "altar_shape.h"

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

// Shared by every draw of the main pass. Material and marker colors are linear.
struct SceneData
{
    mat4 viewProjection;
    mat4 lightViewProjection;
    vec4 lightDirection; // World-space direction towards the light.
    vec4 eye;
    vec4 boardSize;   // Board extent XY, standard ball radius, lava elevation.
    vec4 floorFinish; // Rolling resistance of smooth/rough floor, pattern enabled, blend half-width.
    vec4 materialRegions[materialRegionCount];  // Floor patches: center XY, radius.
    vec4 regionAppearance[materialRegionCount]; // RGB tint and finish.
    AltarData altars[altarSiteCount];
    vec2 cup; // Material radius and rolling resistance.
    float wireframe;
    float reserved;
    vec4 lava;      // Impact XY, flash intensity, animation time.
    vec4 skyOffset; // Displacement XY, framebuffer size ZW.
    vec4 skyMotion; // Galaxy spin XY, cloud drift, meteor intensity.
    vec4 meteor;    // Head XY, unit travel direction ZW.
    vec4 sight;     // Inverse XY extent, wall half-width, distance limit.
    vec4 shadow;    // World units per texel, receiver slope scale, linear filtering, reserved.
    vec3 roomUp;
    float skyBrightness;
    vec4 ball;    // Board-space center and radius. A zero radius disables the caster.
    vec4 contact; // Inverse map span, wall height, throat scale, light reach in pit radii.
    mat4 worldToBoard;
    vec4 ballPaint;   // Linear albedo and panel flag.
    vec4 ballFinish;  // Roughness, metallic, directional map width and slice height.
    mat4 boardToBall; // Inverse of the rotation applied to the football panels.
    vec4 masonry;     // Half frame width and inner corner radius, in board units.
    vec4 trailParams; // Point count and inverse footprint radius.
    vec4 trailBounds[trailCapacity / trailBlock]; // Board XY bounds for each group of segments.
    vec4 trailPoints[trailCapacity]; // Contact XY, age in recovery periods, reciprocal squared length.
};

struct DrawData
{
    mat4 model;
    vec4 color;
    vec4 options; // Shading mode and surface.
};

struct HeatData
{
    mat4 clipToBoard;
    vec4 sight;
    vec4 pit;    // Mouth in board coordinates and radius. Zero radius copies the unmodified scene.
    vec4 column; // Rise against gravity, radial spread.
    float seconds;
    float pixels;
    float flash;
    float lavaZ;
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
    vec4 parameters; // Inverse XY extent, wall half-width, distance limit.
    vec4 origin;     // Board XY.
};
SHARED_CONST int fogAgeOffset = 32; // The fade pass writes one float after MaskData.

#ifdef __cplusplus
// Every other member is a multiple of 16 bytes, so these offsets cover the whole block.
static_assert(offsetof(SceneData, lava) % 16 == 0 && offsetof(SceneData, roomUp) % 16 == 0 &&
              offsetof(SceneData, ball) % 16 == 0 && sizeof(SceneData) % 16 == 0);
static_assert(offsetof(HeatData, seconds) % 16 == 0 && sizeof(HeatData) == 128);
static_assert(offsetof(SceneData, altars) % 16 == 0 && offsetof(AltarData, tint) == 16 &&
              offsetof(AltarData, runes) == 32 && sizeof(AltarData) == 48);
static_assert(sizeof(DrawData) == 96 && sizeof(BloomData) == 24 && sizeof(ContactData) == 12 &&
              sizeof(MaskData) == fogAgeOffset);
} // namespace vt::gpu
#endif

#endif
