#pragma once

#include "render/contact_map.h"
#include "render/turf_texture.h"
#include "render/visibility_mask.h"
#include "render/vk/color_target.h"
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
    BoardRenderer() = default;
    BoardRenderer(const BoardRenderer&) = delete;
    BoardRenderer& operator=(const BoardRenderer&) = delete;

    // Device-lifetime resources: geometry, turf, sky, shadow map, visibility mask and scene uniforms.
    void init(VkPhysicalDevice physicalDevice, VkDevice device);
    void setMesh(VkPhysicalDevice physicalDevice, VkDevice device, const BoardDrawing& drawing);
    // Swapchain-lifetime resources: pipelines compatible with the main render pass.
    void createPipelines(VkDevice device, VkRenderPass renderPass);
    void destroyPipelines(VkDevice device) noexcept;
    void destroy(VkDevice device) noexcept;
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

    void initSky(VkPhysicalDevice physical, VkDevice device);
    void bakeSky(VkCommandBuffer commands);

    boardvk::TurfTexture turf_;
    boardvk::ColorTarget sky_;
    VkPipelineLayout skyLayout_ = VK_NULL_HANDLE;
    VkPipeline skyPipeline_ = VK_NULL_HANDLE;
    bool skyReady_ = false;
    bool lightingTargetsReady_ = false;
    ContactMap contacts_;
    boardvk::ColorTarget ballLight_;
    VkPipeline ballLightPipeline_ = VK_NULL_HANDLE;
    VisibilityMask visibilityMask_;
    glm::mat4 board_{1};

    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline opaquePipeline_ = VK_NULL_HANDLE;
    VkPipeline overlayPipeline_ = VK_NULL_HANDLE;
    VkPipeline glowPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout shadowLayout_ = VK_NULL_HANDLE;
    VkPipeline shadowPipeline_ = VK_NULL_HANDLE;
    VkRenderPass shadowPass_ = VK_NULL_HANDLE;
    VkFramebuffer shadowFramebuffer_ = VK_NULL_HANDLE;
    VkImage shadowImage_ = VK_NULL_HANDLE;
    VkDeviceMemory shadowMemory_ = VK_NULL_HANDLE;
    VkImageView shadowView_ = VK_NULL_HANDLE;
    VkSampler shadowSampler_ = VK_NULL_HANDLE;
    bool linearShadows_ = false;
    VkDescriptorSetLayout descriptorLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkDescriptorSet descriptors_ = VK_NULL_HANDLE;
    VkBuffer scene_ = VK_NULL_HANDLE;
    VkDeviceMemory sceneMemory_ = VK_NULL_HANDLE;
    VkBuffer vertices_ = VK_NULL_HANDLE;
    VkDeviceMemory verticesMemory_ = VK_NULL_HANDLE;
    VkBuffer surfaceVertices_ = VK_NULL_HANDLE;
    VkDeviceSize surfaceVertexOffset_ = 0;
    VkDeviceMemory surfaceMemory_ = VK_NULL_HANDLE;
    std::shared_ptr<const BoardMesh> mesh_;
    std::array<Mesh, static_cast<std::size_t>(BoardSurface::Count)> surfaceRanges_;
    Mesh ball_, beacon_, glow_;
    glm::mat4 lightViewProjection_{1};
    std::optional<std::size_t> prevActiveCheckpoint_;
    bool prevGoalComplete_ = false;
    std::array<float, 4> pulseStart_{-10.f, -10.f, -10.f, -10.f};
};
} // namespace vt
