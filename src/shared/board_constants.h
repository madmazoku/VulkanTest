#ifndef VULKANTEST_BOARD_CONSTANTS_H
#define VULKANTEST_BOARD_CONSTANTS_H

// Board constants used by the simulation, the view and GLSL.
#ifdef __cplusplus
#define SHARED_CONST inline constexpr
namespace vt::gpu
{
#else
#define SHARED_CONST const
#endif

// The ball never changes its size. In metres, like every length on the board.
SHARED_CONST float ballRadius = 0.40f;

// Stable identifiers of board surfaces. The values index BoardSurface.
SHARED_CONST int surfaceFloor = 0;
SHARED_CONST int surfaceFrame = 1;
SHARED_CONST int surfaceHole = 2;
SHARED_CONST int surfaceLava = 3;
SHARED_CONST int surfaceInnerWall = 4;
SHARED_CONST int surfaceWallTop = 5;
SHARED_CONST int surfaceBody = 6;
SHARED_CONST int surfaceCount = 7;

// Covers of the materials. The values index FloorCover.
SHARED_CONST int coverPlain = 0; // One color.
SHARED_CONST int coverLawn = 1;
SHARED_CONST int coverGravel = 2;

// Optical profile on solid walls, independent of their geometry and contact properties.
SHARED_CONST int solidPlain = 0;
SHARED_CONST int solidFieldstone = 1; // Warm rounded stones.
SHARED_CONST int solidGranite = 2;    // Large squared blocks.
SHARED_CONST int solidBasalt = 3;     // Porous rock of hexagonal columns, on every surface they have.
SHARED_CONST int solidDressed = 4;    // The rock of the altars without joints. The mesh has the stones.
SHARED_CONST float wallBaseRed = 0.23f;
SHARED_CONST float wallBaseGreen = 0.38f;
SHARED_CONST float wallBaseBlue = 0.45f;
SHARED_CONST float defaultCoarseness = 0.333333333f;

// Places of the altars in SceneData::altars. Checkpoint i takes firstCheckpointSite + i.
SHARED_CONST int startSite = 0;
SHARED_CONST int goalSite = 1;
SHARED_CONST int firstCheckpointSite = 2;
SHARED_CONST int altarSiteCount = 4;

SHARED_CONST float altarCaptureIdle = 0.0f;
SHARED_CONST float altarCaptureHolding = 1.0f;
SHARED_CONST float altarCaptureComplete = 2.0f;

SHARED_CONST float materialMapSpacing = 0.125f; // Maximum spacing between the material map nodes, in metres.
SHARED_CONST float materialReach = 0.5f; // The map measures distances to a border up to this one, in metres.
SHARED_CONST int trailCapacity = 32;
SHARED_CONST int materialCapacity = 256; // BoardMaterial is one byte.

// Light that the floor reflects onto the ball and the walls. The shadow map also covers the places it comes
// from.
SHARED_CONST float floorLightReach = 2.0f; // Largest distance to the middle of the samples, in ball radii.
SHARED_CONST float floorLightSpread =
    0.55f; // Distance of the samples from their middle, as a share of the reach.
SHARED_CONST float shadowFadeStart =
    0.94f; // Reflected light loses the shadow map between here and its edge at 1.

// The visibility mask keeps the age of a memory in 8 bits. The largest age means unexplored or forgotten.
SHARED_CONST int fogStepsPerHalfLife = 32;
SHARED_CONST int fogExpiredAge = 255;

#include "altar_shape.h"

SHARED_CONST int runeSlotCount = 12;

#ifdef __cplusplus
} // namespace vt::gpu
#endif
#undef SHARED_CONST
#endif
