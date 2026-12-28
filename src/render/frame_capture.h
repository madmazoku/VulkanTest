#pragma once

#include "render/vk/graphics_device.h"
#include "render/vk/resources.h"

namespace vt::boardvk
{
// Copies one presented image to a file. Used by the renderer checks to compare builds.
class FrameCapture
{
  public:
    // Appends the copy after the output pass. The image returns to its presentation layout.
    void record(const GraphicsDevice& gpu, VkCommandBuffer commands, VkImage image, VkExtent2D extent,
                VkFormat format);
    // Call once the recorded commands have completed. Alpha is dropped.
    void save(const char* path) const;

  private:
    Buffer pixels_;
    VkExtent2D extent_{};
    VkFormat format_ = VK_FORMAT_UNDEFINED;
};
} // namespace vt::boardvk
