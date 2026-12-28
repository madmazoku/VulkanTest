#pragma once

#include "render/bloom.h"
#include "render/vk/graphics_device.h"
#include "render/vk/render_pass.h"
#include "render/vk/resources.h"
#include "shared/shader_interface.h"
#include "view/frame_scene.h"
#include <optional>
#include <vulkan/vulkan.h>

namespace vt
{
// HDR scene render pass (device lifetime) plus swapchain-sized targets, bloom and heat haze composition.
// Call bloom() between ending the scene render pass and beginning the output pass.
class ScenePass
{
  public:
    explicit ScenePass(const boardvk::GraphicsDevice& gpu);
    VkRenderPass renderPass() const
    {
        return pass_;
    }
    // Create or replace swapchain-sized targets and the composition pipeline. The device must be idle.
    void setOutput(const boardvk::GraphicsDevice& gpu, VkExtent2D extent, VkRenderPass output,
                   VkFormat outputFormat, VkDescriptorImageInfo sight);
    void releaseOutput() noexcept;

    [[nodiscard]] boardvk::ScopedRenderPass begin(VkCommandBuffer commands) const;
    void bloom(VkCommandBuffer commands) const
    {
        targets_->bloom.record(commands);
    }
    void composite(VkCommandBuffer commands, const FrameScene& frame, const BoardCamera& camera,
                   const gpu::SightMapping& sight) const;

  private:
    struct Targets
    {
        VkExtent2D extent{};
        boardvk::Image color, depth;
        Bloom bloom;
        boardvk::Framebuffer framebuffer;
        boardvk::Pipeline pipeline;
    };

    void createPass(VkDevice device);
    void createDescriptors(VkDevice device);

    VkFormat colorFormat_ = VK_FORMAT_UNDEFINED;
    VkFormat depthFormat_ = VK_FORMAT_UNDEFINED;
    boardvk::RenderPass pass_;
    boardvk::Sampler sampler_;
    boardvk::DescriptorSetLayout setLayout_;
    boardvk::DescriptorPool pool_;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    boardvk::PipelineLayout layout_;
    std::optional<Targets> targets_;
};
} // namespace vt
