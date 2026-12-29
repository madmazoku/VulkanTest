#ifndef VULKANTEST_BOARD_BINDINGS_GLSL
#define VULKANTEST_BOARD_BINDINGS_GLSL

#include "../../src/shared/shader_interface.h"

// Every descriptor slot shared by the board and sphere-radiance passes (set 0, bindings 0..11).
// Keep push_constant DrawData in board_scene.glsl so passes without per-draw pushes stay lean.
layout(set = 0, binding = sceneBinding) uniform SceneBlock { SceneData scene; };
layout(set = 0, binding = shadowMapBinding) uniform sampler2DShadow shadowMap;
layout(std430, set = 0, binding = materialMapBinding) readonly buffer MaterialMap {
    uint nodes[];
} materialMap;
layout(set = 0, binding = sightMaskBinding) uniform sampler2D sightMask;
layout(set = 0, binding = skyBinding) uniform sampler2D skyAtlas;
layout(set = 0, binding = contactMapBinding) uniform sampler2D contactMap;
layout(set = 0, binding = geometryMapBinding) uniform sampler2D geometryMap;
layout(set = 0, binding = ballLightBinding) uniform sampler2D ballLightMap;
layout(std430, set = 0, binding = lavaLightsBinding) readonly buffer LavaLights {
    uvec2 ranges[lavaLightSide * lavaLightSide];
    LavaLightDisk disks[];
} pits;
layout(set = 0, binding = gardenBinding) uniform sampler2DArray garden;
layout(std430, set = 0, binding = gardenGridBinding) readonly buffer GardenGrid {
    GardenHeader header;
    GardenGroup groups[];
} gardenGrid;
// Not a storage buffer: Vulkan promises only four outputs and storage buffers together in a fragment
// shader. The color and the three buffers above use them all.
layout(set = 0, binding = materialLooksBinding) uniform MaterialLooks {
    MaterialLook looks[materialCapacity];
} materials;

#endif
