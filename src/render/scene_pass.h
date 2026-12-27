#pragma once

#include "render/bloom.h"
#include "render/vk/resources.h"
#include "shared/shader_interface.h"
#include "view/frame_scene.h"
#include <vulkan/vulkan.h>

namespace vt
{
// Swapchain-sized HDR scene color and depth, and their composition into the output with bloom and heat haze.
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
    void bloom(VkCommandBuffer commands) const
    {
        bloom_.record(commands);
    }
    void composite(VkCommandBuffer commands, const FrameScene& frame, const BoardCamera& camera,
                   const gpu::SightMapping& sight) const;

  private:
    void createPass(VkPhysicalDevice physical, VkDevice device);
    void createPipeline(VkDevice device, VkRenderPass output, VkFormat outputFormat,
                        VkDescriptorImageInfo sight);
    VkExtent2D extent_;
    boardvk::Image color_, depth_;
    Bloom bloom_;
    boardvk::RenderPass pass_;
    boardvk::Framebuffer framebuffer_;
    boardvk::Sampler sampler_;
    boardvk::DescriptorSetLayout setLayout_;
    boardvk::DescriptorPool pool_;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    boardvk::PipelineLayout layout_;
    boardvk::Pipeline pipeline_;
};
} // namespace vt
