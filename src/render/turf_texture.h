#pragma once

#include "render/vk/graphics_device.h"
#include "render/vk/staged_upload.h"

namespace vt::boardvk
{
// Turf, plant atlases and gravel shared by every layout and both cameras.
class TurfTexture
{
  public:
    explicit TurfTexture(const GraphicsDevice& gpu);
    void prepare(VkCommandBuffer commands);
    // Call before the commands of the retired frames are destroyed.
    void releaseCompletedUpload() noexcept
    {
        upload_.releaseCompleted();
    }
    VkDescriptorImageInfo descriptor() const
    {
        return {sampler_, image_.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    }

  private:
    Image image_;
    Sampler sampler_;
    StagedUpload upload_;
};
} // namespace vt::boardvk
