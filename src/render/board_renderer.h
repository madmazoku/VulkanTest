#pragma once

#include "render/contact_map.h"
#include "render/shadow_map.h"
#include "render/sky_texture.h"
#include "render/turf_texture.h"
#include "render/visibility_mask.h"
#include "render/vk/color_target.h"
#include "view/altar_pulses.h"
#include "view/camera.h"
#include "view/visual_geometry.h"
#include <memory>
#include <vulkan/vulkan.h>

namespace vt
{
// Draws the board using the selected camera and a fixed world-space light.
// Visibility and shadow passes run before the main render pass, so prepare() must precede it.
class BoardRenderer
{
  public:
    // Device-lifetime resources: geometry, turf, sky, shadow map, visibility mask and scene uniforms.
    BoardRenderer(VkPhysicalDevice physicalDevice, VkDevice device);
    BoardRenderer(const BoardRenderer&) = delete;
    BoardRenderer& operator=(const BoardRenderer&) = delete;

    void setMesh(VkPhysicalDevice physicalDevice, VkDevice device, const BoardDrawing& drawing);
    // Swapchain-lifetime resources: pipelines compatible with the main render pass.
    void createPipelines(VkDevice device, VkRenderPass renderPass);
    void destroyPipelines() noexcept;
    const VisibilityMask& visibilityMask() const
    {
        return visibilityMask_;
    }
    // Records the visibility mask, scene upload and shadow pass; call outside any render pass.
    void prepare(VkCommandBuffer commands, VkExtent2D extent, const LevelDefinition& level,
                 const WorldFrame& world, const BoardCamera& camera, const BoardView& view,
                 const VisibilityFrame& sight);
    // Records the lit scene; call inside the main render pass after prepare().
    void draw(VkCommandBuffer commands, VkExtent2D extent, const LevelDefinition& level,
              const WorldFrame& world, bool skyOnly) const;

  private:
    using Mesh = BoardDrawRange;

    void createGeometry(VkPhysicalDevice physicalDevice, VkDevice device);
    void createDescriptors(VkDevice device);
    void createBallLightPipeline(VkDevice device);

    boardvk::TurfTexture turf_;
    SkyTexture sky_;
    bool lightingTargetsReady_ = false;
    ContactMap contacts_;
    ShadowMap shadows_;
    boardvk::ColorTarget ballLight_;
    boardvk::Pipeline ballLightPipeline_;
    VisibilityMask visibilityMask_;
    glm::mat4 board_{1};

    boardvk::PipelineLayout layout_;
    boardvk::Pipeline opaquePipeline_;
    boardvk::Pipeline overlayPipeline_;
    boardvk::Pipeline glowPipeline_;
    boardvk::DescriptorSetLayout descriptorLayout_;
    boardvk::DescriptorPool descriptorPool_;
    VkDescriptorSet descriptors_ = VK_NULL_HANDLE;
    boardvk::Buffer scene_;
    boardvk::Buffer vertices_;
    boardvk::Buffer surfaceVertices_;
    VkDeviceSize surfaceVertexOffset_ = 0;
    std::shared_ptr<const BoardMesh> mesh_;
    std::array<Mesh, static_cast<std::size_t>(BoardSurface::Count)> surfaceRanges_;
    Mesh ball_, beacon_, glow_;
    AltarPulses altarPulses_;
};
} // namespace vt
