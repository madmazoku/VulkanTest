#pragma once

#include "board_camera.h"
#include <span>
#include <vulkan/vulkan.h>

namespace vt
{
struct CheckpointMarker
{
    glm::vec2 position;
    float progress;
    bool active;
};

// Draws the board using the selected camera and a fixed world-space light.
// A depth-only shadow pass runs before the main render pass, so prepare() must precede it.
class BoardRenderer
{
  public:
    BoardRenderer() = default;
    BoardRenderer(const BoardRenderer&) = delete;
    BoardRenderer& operator=(const BoardRenderer&) = delete;

    // Device-lifetime resources: geometry, shadow map and scene uniforms.
    void init(VkPhysicalDevice physicalDevice, VkDevice device);
    // Swapchain-lifetime resources: pipelines compatible with the main render pass.
    void createPipelines(VkDevice device, VkRenderPass renderPass);
    void destroyPipelines(VkDevice device) noexcept;
    void destroy(VkDevice device) noexcept;
    // Records scene upload and the shadow pass; call outside any render pass.
    void prepare(VkCommandBuffer commands, VkExtent2D extent, const LevelDefinition& level,
                 const WorldFrame& world, BoardView view) const;
    // Records the lit scene; call inside the main render pass after prepare().
    void draw(VkCommandBuffer commands, VkExtent2D extent, const LevelDefinition& level,
              const WorldFrame& world, BoardView view, std::span<const CheckpointMarker> checkpoints) const;

  private:
    struct Mesh
    {
        uint32_t first = 0;
        uint32_t count = 0;
    };

    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline opaquePipeline_ = VK_NULL_HANDLE;
    VkPipeline overlayPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout shadowLayout_ = VK_NULL_HANDLE;
    VkPipeline shadowPipeline_ = VK_NULL_HANDLE;
    VkRenderPass shadowPass_ = VK_NULL_HANDLE;
    VkFramebuffer shadowFramebuffer_ = VK_NULL_HANDLE;
    VkImage shadowImage_ = VK_NULL_HANDLE;
    VkDeviceMemory shadowMemory_ = VK_NULL_HANDLE;
    VkImageView shadowView_ = VK_NULL_HANDLE;
    VkSampler shadowSampler_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkDescriptorSet descriptors_ = VK_NULL_HANDLE;
    VkBuffer scene_ = VK_NULL_HANDLE;
    VkDeviceMemory sceneMemory_ = VK_NULL_HANDLE;
    VkBuffer vertices_ = VK_NULL_HANDLE;
    VkDeviceMemory verticesMemory_ = VK_NULL_HANDLE;
    Mesh floor_, wall_, ball_, ring_, arrow_, disk_, beacon_;
};
} // namespace vt
