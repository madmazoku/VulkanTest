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

bool ballAboveLava(const WorldFrame& world, const BoardMesh* mesh = nullptr);

// What the shaders need to know about the passes that run before the scene.
struct ScenePassInputs
{
    gpu::SightMapping sight{};
    float contactScale = 0; // ContactMap::scale().
    bool linearShadows = false;
    AltarPulses::Strengths altarPulses{};
};

// Fills the uniform buffer shared by the board shaders.
gpu::SceneData makeSceneData(VkExtent2D extent, const FrameScene& frame, const BoardCamera& camera,
                             const ScenePassInputs& passes, const AltarVisuals& visuals);
} // namespace vt
