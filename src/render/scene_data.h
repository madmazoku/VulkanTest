#pragma once

#include "shared/shader_interface.h"
#include "view/altar_pulses.h"
#include "view/frame_scene.h"
#include <cstddef>
#include <vulkan/vulkan.h>

namespace vt
{
// Distance slices of 32 longitudes by 16 latitudes. See ball_light.frag.
inline constexpr VkExtent2D ballLightExtent{32, gpu::ballLightSlices * 16};

// Colors are in sRGB.
glm::vec3 goalTint(GoalState goal);
glm::vec3 checkpointTint(bool active);
glm::vec4 appearance(BoardMaterial material); // The shader finish is in alpha.

// From 0 to 1 while the ball is held on the checkpoint, and 1 while it is active.
float checkpointProgress(const WorldFrame& world, std::size_t index);
bool ballAboveLava(const LevelDefinition& level, const WorldFrame& world);

// What the shaders need to know about the passes that run before the scene.
struct ScenePassInputs
{
    glm::vec4 sight{0};   // VisibilityMask::parameters().
    glm::vec2 contact{0}; // ContactMap::parameters().
    bool linearShadows = false;
    AltarPulses::Strengths altarPulses{};
};

// Fills the uniform buffer shared by the board shaders.
gpu::SceneData makeSceneData(VkExtent2D extent, const FrameScene& frame, const BoardCamera& camera,
                             const ScenePassInputs& passes);
} // namespace vt
