#pragma once

#include "render/bloom.h"
#include "render/vk/graphics_device.h"
#include "render/vk/pipeline.h"
#include "render/vk/render_pass.h"
#include "render/vk/resources.h"
#include "shared/shader_interface.h"
#include "view/frame_scene.h"
#include <optional>
#include <vulkan/vulkan.h>

namespace vt
{
// HDR scene render pass and pipelines (device lifetime) plus swapchain-sized targets, bloom and heat haze
// composition.
// Call bloom() between ending the scene render pass and beginning the output pass.
class ScenePass
{
  public:
    // Submits nothing, so a worker thread may do it.
    ScenePass(const boardvk::GraphicsDevice& gpu, boardvk::PipelineBuilder& pipelines, VkFormat outputFormat);
    VkRenderPass renderPass() const
    {
        return pass_;
    }
    // Create or replace swapchain-sized targets. The device must be idle. Only a different output format
    // needs a new pipeline.
    void setOutput(const boardvk::GraphicsDevice& gpu, boardvk::PipelineBuilder& pipelines, VkExtent2D extent,
                   VkFormat outputFormat, VkDescriptorImageInfo sight);
    void releaseOutput() noexcept;

    [[nodiscard]] boardvk::ScopedRenderPass begin(VkCommandBuffer commands) const;
    void bloom(VkCommandBuffer commands) const
    {
        bloom_.record(commands);
    }
    void composite(VkCommandBuffer commands, const FrameScene& frame, const BoardCamera& camera,
                   const gpu::SightMapping& sight) const;

  private:
    struct Targets
    {
        VkExtent2D extent{};
        boardvk::Image color, depth;
        boardvk::Framebuffer framebuffer;
    };

    void createPass(VkDevice device);
    void createDescriptors(VkDevice device);
    void createPipeline(VkDevice device, boardvk::PipelineBuilder& pipelines, VkFormat outputFormat);

    VkFormat colorFormat_ = VK_FORMAT_UNDEFINED;
    VkFormat depthFormat_ = VK_FORMAT_UNDEFINED;
    boardvk::RenderPass pass_;
    boardvk::Sampler sampler_;
    boardvk::DescriptorSetLayout setLayout_;
    boardvk::DescriptorPool pool_;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    boardvk::PipelineLayout layout_;
    VkFormat outputFormat_ = VK_FORMAT_UNDEFINED;
    boardvk::Pipeline pipeline_;
    Bloom bloom_;
    std::optional<Targets> targets_;
};
} // namespace vt
