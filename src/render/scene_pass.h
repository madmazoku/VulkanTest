#pragma once

#include "render/vk/resources.h"
#include "view/camera.h"
#include "view/visual_geometry.h"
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
    ScenePass(VkPhysicalDevice physical, VkDevice device, VkExtent2D extent, VkRenderPass output,
              VkFormat outputFormat, VkDescriptorImageInfo sight);
    VkRenderPass renderPass() const
    {
        return pass_;
    }
    void begin(VkCommandBuffer commands) const;
    void bloom(VkCommandBuffer commands) const;
    void composite(VkCommandBuffer commands, const BoardCamera& camera, const BoardView& view,
                   std::span<const HeatSource> sources, const WorldFrame& world, glm::vec4 sight) const;

  private:
    static constexpr std::size_t bloomLevels = 3;
    struct BloomLevel
    {
        VkExtent2D extent{};
        boardvk::Image image;
        boardvk::Framebuffer downFramebuffer;
        boardvk::Framebuffer upFramebuffer;
        VkDescriptorSet readSet = VK_NULL_HANDLE;
    };
    void createBloom(VkPhysicalDevice physical, VkDevice device);
    void createPipeline(VkDevice device, VkRenderPass output, VkFormat outputFormat,
                        VkDescriptorImageInfo sight);
    VkExtent2D extent_;
    boardvk::Image color_, depth_;
    std::array<BloomLevel, bloomLevels> bloom_{};
    boardvk::RenderPass pass_;
    boardvk::Framebuffer framebuffer_;
    boardvk::RenderPass bloomDownPass_;
    boardvk::RenderPass bloomUpPass_;
    boardvk::Sampler sampler_;
    boardvk::Sampler bloomSampler_;
    boardvk::DescriptorSetLayout setLayout_;
    boardvk::DescriptorPool pool_;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    boardvk::DescriptorSetLayout bloomSetLayout_;
    boardvk::DescriptorPool bloomPool_;
    VkDescriptorSet bloomSceneSet_ = VK_NULL_HANDLE;
    boardvk::PipelineLayout layout_;
    boardvk::Pipeline pipeline_;
    boardvk::PipelineLayout bloomLayout_;
    boardvk::Pipeline bloomDownPipeline_;
    boardvk::Pipeline bloomUpPipeline_;
};
} // namespace vt
