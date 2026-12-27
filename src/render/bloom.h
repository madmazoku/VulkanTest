#pragma once

#include "render/vk/resources.h"
#include <array>
#include <cstddef>

namespace vt
{
// Blurred light around bright pixels of the scene, built in a pyramid of shrinking images.
class Bloom
{
  public:
    Bloom(VkPhysicalDevice physical, VkDevice device, VkExtent2D sceneExtent, VkImageView scene);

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
    void createPasses(VkDevice device, VkFormat format);
    void createDescriptorPool(VkDevice device);
    VkDescriptorSet makeReadSet(VkDevice device, VkImageView view) const;
    void createLevels(VkPhysicalDevice physical, VkDevice device, VkFormat format);
    void createPipelines(VkDevice device);

    VkExtent2D sceneExtent_;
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
