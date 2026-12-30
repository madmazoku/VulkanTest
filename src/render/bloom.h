#pragma once

#include "render/vk/graphics_device.h"
#include "render/vk/pipeline.h"
#include "render/vk/resources.h"
#include <array>
#include <cstddef>

namespace vt
{
// Blurred light around bright pixels of the scene, built in a pyramid of shrinking images. The pipelines
// live as long as the device, the images as long as the window size.
class Bloom
{
  public:
    Bloom(const boardvk::GraphicsDevice& gpu, boardvk::PipelineBuilder& pipelines);

    // Create or replace the images for a scene of this size. The device must be idle.
    void setScene(const boardvk::GraphicsDevice& gpu, VkExtent2D sceneExtent, VkImageView scene);
    void releaseScene() noexcept;

    // Call outside any render pass, once the scene is ready for sampling.
    void record(VkCommandBuffer commands) const;
    // The finest level holds the result.
    VkDescriptorImageInfo descriptor() const
    {
        return {sampler_, levels_[0].image.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    }

  private:
    static constexpr std::size_t levelCount = 3;
    struct Level
    {
        VkExtent2D extent{};
        boardvk::Image image;
        boardvk::Framebuffer downFramebuffer;
        boardvk::Framebuffer upFramebuffer;
        VkDescriptorSet readSet = VK_NULL_HANDLE;
    };
    void createDescriptors(VkDevice device);
    void createPipelines(VkDevice device, boardvk::PipelineBuilder& pipelines);
    void bindSource(VkDevice device, VkDescriptorSet set, VkImageView view) const;

    VkExtent2D sceneExtent_{};
    boardvk::Sampler sampler_;
    boardvk::RenderPass downPass_;
    boardvk::RenderPass upPass_;
    boardvk::DescriptorSetLayout setLayout_;
    boardvk::DescriptorPool pool_;
    VkDescriptorSet sceneSet_ = VK_NULL_HANDLE;
    std::array<Level, levelCount> levels_;
    boardvk::PipelineLayout layout_;
    boardvk::Pipeline downPipeline_;
    boardvk::Pipeline upPipeline_;
};
} // namespace vt
