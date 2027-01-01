#ifndef VULKANTEST_BOARD_PARTS_GLSL
#define VULKANTEST_BOARD_PARTS_GLSL

#include "board_scene.glsl"

// Surfaces, ball and sky. The glow of the lava and the beacons have small shaders of their own.
// Every part is compiled into a pipeline of its own, so the driver drops the code of the others.
layout(constant_id = 0) const int boardPart = 0; // One of the part constants.
const bool floorPart = boardPart == partFloor || boardPart == partAltarFloor;
const bool altarsNear = boardPart == partAltarFloor || boardPart == partAltarWall || boardPart == partBall;

#endif
