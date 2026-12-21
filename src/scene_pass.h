#pragma once

#include "board_camera.h"
#include "board_visual_geometry.h"
#include <array>
#include <span>
#include <vulkan/vulkan.h>

namespace vt
{
// Swapchain-sized HDR scene color and depth plus a mip-chain bloom pyramid.
// Call bloom() between ending the scene render pass and beginning the output pass.
class ScenePass
{
  public:
    ScenePass() = default;
    ScenePass(const ScenePass&) = delete;
    ScenePass& operator=(const ScenePass&) = delete;
    void init(VkPhysicalDevice physical, VkDevice device, VkExtent2D extent, VkRenderPass output,
              VkFormat outputFormat, VkDescriptorImageInfo sight);
    void destroy(VkDevice device) noexcept;
    VkRenderPass renderPass() const
    {
        return pass_;
    }
    void begin(VkCommandBuffer commands) const;
    void bloom(VkCommandBuffer commands) const;
    void composite(VkCommandBuffer commands, const BoardCamera& camera, const BoardView& view,
                   std::span<const HeatSource> sources, const WorldFrame& world, glm::vec4 sight) const;

  private:
    static constexpr std::size_t bloomLevels = 4;
    struct Target
    {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkExtent2D extent{};
    };
    struct BloomLevel
    {
        Target target;
        VkFramebuffer downFramebuffer = VK_NULL_HANDLE;
        VkFramebuffer upFramebuffer = VK_NULL_HANDLE;
        VkDescriptorSet readSet = VK_NULL_HANDLE;
    };
    void createTarget(VkPhysicalDevice physical, VkDevice device, Target& target, VkExtent2D extent,
                      VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect);
    void createBloom(VkPhysicalDevice physical, VkDevice device);
    void createPipeline(VkDevice device, VkRenderPass output, VkFormat outputFormat,
                        VkDescriptorImageInfo sight);
    VkExtent2D extent_{};
    Target color_, depth_;
    std::array<BloomLevel, bloomLevels> bloom_{};
    VkRenderPass pass_ = VK_NULL_HANDLE;
    VkFramebuffer framebuffer_ = VK_NULL_HANDLE;
    VkRenderPass bloomDownPass_ = VK_NULL_HANDLE;
    VkRenderPass bloomUpPass_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkSampler bloomSampler_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout bloomSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool bloomPool_ = VK_NULL_HANDLE;
    VkDescriptorSet bloomSceneSet_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout bloomLayout_ = VK_NULL_HANDLE;
    VkPipeline bloomDownPipeline_ = VK_NULL_HANDLE;
    VkPipeline bloomUpPipeline_ = VK_NULL_HANDLE;
};
} // namespace vt
