#pragma once

#include "render/vk/resources.h"

namespace vt::boardvk
{
// Turf, plant atlases and gravel shared by every layout and both cameras.
class TurfTexture
{
  public:
    TurfTexture(VkPhysicalDevice physical, VkDevice device);
    void prepare(VkCommandBuffer commands);
    void releaseCompletedUpload() noexcept;
    VkDescriptorImageInfo descriptor() const
    {
        return {sampler_, image_.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    }

  private:
    Image image_;
    Sampler sampler_;
    Buffer staging_; // Empty once the upload has completed.
    VkCommandBuffer uploadFrame_ = VK_NULL_HANDLE;
};
} // namespace vt::boardvk
