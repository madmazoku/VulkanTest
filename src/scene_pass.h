#pragma once

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

namespace vt
{
// Swapchain-sized scene color and depth. The final pass samples color before drawing the HUD.
class ScenePass
{
  public:
    ScenePass() = default;
    ScenePass(const ScenePass&) = delete;
    ScenePass& operator=(const ScenePass&) = delete;
    void init(VkPhysicalDevice physical, VkDevice device, VkExtent2D extent, VkRenderPass output);
    void destroy(VkDevice device) noexcept;
    VkRenderPass renderPass() const
    {
        return pass_;
    }
    void begin(VkCommandBuffer commands) const;
    void composite(VkCommandBuffer commands, const glm::mat3& clipToPlane, float seconds, float zoom,
                   bool enabled) const;

  private:
    struct Target
    {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
    };
    void createTarget(VkPhysicalDevice physical, VkDevice device, Target& target, VkFormat format,
                      VkImageUsageFlags usage, VkImageAspectFlags aspect);
    void createPipeline(VkDevice device, VkRenderPass output);
    VkExtent2D extent_{};
    Target color_, depth_;
    VkRenderPass pass_ = VK_NULL_HANDLE;
    VkFramebuffer framebuffer_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
};
} // namespace vt
