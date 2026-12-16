#pragma once

#include "visibility.h"
#include <glm/vec4.hpp>
#include <vulkan/vulkan.h>

namespace vt
{
// One board-space texture. R stores current distance and G stores logarithmic age.
class VisibilityMask
{
  public:
    VisibilityMask() = default;
    VisibilityMask(const VisibilityMask&) = delete;
    VisibilityMask& operator=(const VisibilityMask&) = delete;

    void init(VkPhysicalDevice physical, VkDevice device);
    void destroy(VkDevice device) noexcept;
    // Only called when the previous level is no longer in flight.
    void setMesh(VkPhysicalDevice physical, VkDevice device, const BoardMesh& mesh);
    void record(VkCommandBuffer commands, const VisibilityFrame& sight);
    VkDescriptorImageInfo descriptor() const;
    glm::vec4 parameters() const
    {
        return parameters_;
    }

  private:
    void createPipeline(VkDevice device);

    VkImage image_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    VkImageView view_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkRenderPass pass_ = VK_NULL_HANDLE;
    VkFramebuffer framebuffer_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkPipeline agePipeline_ = VK_NULL_HANDLE;
    VkBuffer vertices_ = VK_NULL_HANDLE;
    VkDeviceMemory verticesMemory_ = VK_NULL_HANDLE;
    VkDeviceSize capacity_ = 0;
    glm::vec4 parameters_{0}; // Inverse XY extent, wall half-width, distance limit.
    glm::vec2 lastOrigin_{0};
    FogClock lastClock_;
    bool initialized_ = false;
    bool ready_ = false;
};
} // namespace vt
